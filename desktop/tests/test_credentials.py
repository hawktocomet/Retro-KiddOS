"""Provider secrets use only OS credential-store backends."""
import types
import unittest

from kiddos_manager.credentials import CredentialStore


class SecureBackend:
    __module__ = "keyring.backends.SecretService"

    def __init__(self):
        self.values = {}

    def get_password(self, service, name):
        return self.values.get((service, name))

    def set_password(self, service, name, value):
        self.values[(service, name)] = value

    def delete_password(self, service, name):
        self.values.pop((service, name), None)


class PlaintextBackend:
    __module__ = "keyrings.alt.file"


class WindowsCredentialManagerBackend(SecureBackend):
    __module__ = "keyring.backends.Windows"


class CredentialStoreTests(unittest.TestCase):
    def module(self, backend):
        return types.SimpleNamespace(
            get_keyring=lambda: backend,
            errors=types.SimpleNamespace(PasswordDeleteError=type("PasswordDeleteError", (Exception,), {})),
        )

    def test_secret_is_written_to_os_backend_and_deleted_without_config_leak(self):
        backend = SecureBackend()
        store = CredentialStore(self.module(backend))
        store.set("tmdb_api_read_token", "synthetic-secret")
        self.assertEqual(store.get("tmdb_api_read_token"), "synthetic-secret")
        self.assertEqual(set(backend.values.values()), {"synthetic-secret"})
        store.set("tmdb_api_read_token", "")
        self.assertIsNone(store.get("tmdb_api_read_token"))

    def test_plaintext_keyring_backend_is_rejected(self):
        store = CredentialStore(self.module(PlaintextBackend()))
        with self.assertRaisesRegex(RuntimeError, "not an operating-system keyring"):
            store.set("tmdb_api_read_token", "synthetic-secret")

    def test_mock_windows_credential_manager_backend_is_supported(self):
        backend = WindowsCredentialManagerBackend()
        store = CredentialStore(self.module(backend))
        store.set("screenscraper_devpassword", "synthetic-test-password")
        self.assertEqual(store.get("screenscraper_devpassword"), "synthetic-test-password")


if __name__ == "__main__":
    unittest.main()
