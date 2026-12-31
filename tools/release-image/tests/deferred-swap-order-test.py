#!/usr/bin/env python3
"""Regression: deferred stock swap must not participate in early swap.target."""
from pathlib import Path
import runpy
import tempfile
from graphlib import CycleError, TopologicalSorter

BUILDER = runpy.run_path(str(Path(__file__).resolve().parents[1] / "build-owned-boot.py"))

STOCK_SWAP = """[Unit]
Description=Mounting swapfile
DefaultDependencies=false

Before=swap.target shutdown.target
Conflicts=shutdown.target
Wants=swap.target

ConditionPathExists=/proc/swaps
ConditionKernelCommandLine=!noswap
ConditionKernelCommandLine=!installer

[Service]
Environment=HOME=/storage
Type=oneshot
ExecStartPre=/usr/lib/libreelec/mount-swap create
ExecStart=/usr/lib/libreelec/mount-swap mount
RemainAfterExit=yes

[Install]
WantedBy=basic.target
"""

def ordering_graph(swap, dropin):
    # Model the exact early-boot cycle observed on the handheld, including
    # tmp.mount Before=local-fs.target and After=swap.target.
    graph = {
        "swap.target": set(),
        "tmp.mount": {"swap.target"},
        "local-fs.target": {"tmp.mount"},
        "kiddos-hardware.service": {"storage.mount", "tmp.mount"},
        "kiddos-home.service": {"kiddos-hardware.service", "storage-roms.mount", "tmp.mount"},
        "swap.service": set(),
        "kiddos.target": {"kiddos-home.service", "swap.service"},
    }
    for line in (swap + "\n" + dropin).splitlines():
        key, _, values = line.partition("=")
        for name in values.split():
            if key == "Before":
                graph.setdefault(name, set()).add("swap.service")
            elif key == "After":
                graph["swap.service"].add(name)
    return graph

def main():
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        units = root / "usr/lib/systemd/system"
        (units / "basic.target.wants").mkdir(parents=True)
        (units / "kiddos.target.wants").mkdir()
        (units / "swap.service.d").mkdir()
        swap = units / "swap.service"
        swap.write_text(STOCK_SWAP)
        (units / "basic.target.wants/swap.service").symlink_to("../swap.service")
        (units / "kiddos.target.wants/swap.service").symlink_to("../swap.service")
        dropin = units / "swap.service.d/20-kiddos-deferred.conf"
        dropin.write_text("[Unit]\nDefaultDependencies=no\nAfter=local-fs.target kiddos-home.service\n")
        try:
            list(TopologicalSorter(ordering_graph(swap.read_text(), dropin.read_text())).static_order())
        except CycleError:
            pass
        else:
            raise AssertionError("fixture must reproduce the reported boot cycle")
        BUILDER["configure_deferred_swap"](root)
        BUILDER["verify_deferred_swap"](root)
        order = list(TopologicalSorter(ordering_graph(swap.read_text(), dropin.read_text())).static_order())
        assert order.index("swap.target") < order.index("tmp.mount")
        assert order.index("kiddos-home.service") < order.index("swap.service")
        assert "ExecStartPre=/usr/lib/libreelec/mount-swap create" in swap.read_text()
        assert "ExecStart=/usr/lib/libreelec/mount-swap mount" in swap.read_text()
        assert "ConditionKernelCommandLine=!noswap" in swap.read_text()
        with dropin.open("a") as stream:
            stream.write("Before=swap.target\n")
        try:
            BUILDER["verify_deferred_swap"](root)
        except ValueError:
            pass
        else:
            raise AssertionError("validator accepted reintroduced swap.target coupling")
    print("PASS: observed cycle reproduced, removed, and rejected if reintroduced")

if __name__ == "__main__":
    main()
