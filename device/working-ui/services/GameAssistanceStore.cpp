// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "GameAssistanceStore.hpp"

#include "GameAssistanceCatalogTrust.hpp"
#include "GamePlatform.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

namespace KiddosGames {
namespace {

constexpr std::uint32_t kSha256RoundConstants[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b,
    0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
    0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7,
    0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
    0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152,
    0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
    0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
    0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819,
    0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
    0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

std::uint32_t rotateRight(std::uint32_t value, unsigned count) {
    return (value >> count) | (value << (32U - count));
}

std::string sha256Text(const std::string& text) {
    std::vector<unsigned char> bytes(text.begin(), text.end());
    const std::uint64_t bitLength =
        static_cast<std::uint64_t>(bytes.size()) * 8ULL;
    bytes.push_back(0x80);
    while ((bytes.size() % 64U) != 56U) bytes.push_back(0);
    for (int shift = 56; shift >= 0; shift -= 8)
        bytes.push_back(static_cast<unsigned char>(bitLength >> shift));

    std::uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };
    for (std::size_t block = 0; block < bytes.size(); block += 64U) {
        std::uint32_t words[64]{};
        for (std::size_t index = 0; index < 16; ++index) {
            const std::size_t at = block + index * 4U;
            words[index] = (static_cast<std::uint32_t>(bytes[at]) << 24U) |
                (static_cast<std::uint32_t>(bytes[at + 1]) << 16U) |
                (static_cast<std::uint32_t>(bytes[at + 2]) << 8U) |
                static_cast<std::uint32_t>(bytes[at + 3]);
        }
        for (std::size_t index = 16; index < 64; ++index) {
            const std::uint32_t x = words[index - 15];
            const std::uint32_t y = words[index - 2];
            const std::uint32_t s0 = rotateRight(x, 7) ^ rotateRight(x, 18) ^ (x >> 3U);
            const std::uint32_t s1 = rotateRight(y, 17) ^ rotateRight(y, 19) ^ (y >> 10U);
            words[index] = words[index - 16] + s0 + words[index - 7] + s1;
        }
        std::uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
        std::uint32_t e = state[4], f = state[5], g = state[6], h = state[7];
        for (std::size_t index = 0; index < 64; ++index) {
            const std::uint32_t sum1 = rotateRight(e, 6) ^ rotateRight(e, 11) ^
                                       rotateRight(e, 25);
            const std::uint32_t choice = (e & f) ^ (~e & g);
            const std::uint32_t temp1 = h + sum1 + choice +
                kSha256RoundConstants[index] + words[index];
            const std::uint32_t sum0 = rotateRight(a, 2) ^ rotateRight(a, 13) ^
                                       rotateRight(a, 22);
            const std::uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t temp2 = sum0 + majority;
            h = g; g = f; f = e; e = d + temp1;
            d = c; c = b; b = a; a = temp1 + temp2;
        }
        state[0] += a; state[1] += b; state[2] += c; state[3] += d;
        state[4] += e; state[5] += f; state[6] += g; state[7] += h;
    }
    std::ostringstream output;
    output << std::hex << std::setfill('0');
    for (std::uint32_t value : state) output << std::setw(8) << value;
    return output.str();
}

bool isHex(const std::string& value, std::size_t length) {
    return value.size() == length && std::all_of(value.begin(), value.end(),
        [](unsigned char c) { return std::isxdigit(c) != 0; });
}

bool parseUnsigned(const std::string& value, std::uint64_t& result) {
    if (value.empty() || !std::all_of(value.begin(), value.end(),
            [](unsigned char c) { return std::isdigit(c) != 0; }))
        return false;
    try {
        std::size_t consumed = 0;
        result = std::stoull(value, &consumed);
        return consumed == value.size();
    } catch (...) {
        return false;
    }
}

bool percentDecode(const std::string& value, std::string& decoded) {
    decoded.clear();
    for (std::size_t index = 0; index < value.size(); ++index) {
        if (value[index] != '%') {
            decoded.push_back(value[index]);
            continue;
        }
        if (index + 2 >= value.size()) return false;
        const auto digit = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const int high = digit(value[index + 1]);
        const int low = digit(value[index + 2]);
        if (high < 0 || low < 0 || (high == 0 && low == 0)) return false;
        decoded.push_back(static_cast<char>((high << 4) | low));
        index += 2;
    }
    return true;
}

std::vector<std::string> splitTabs(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t begin = 0;
    while (true) {
        const auto end = line.find('\t', begin);
        fields.push_back(line.substr(begin,
            end == std::string::npos ? std::string::npos : end - begin));
        if (end == std::string::npos) break;
        begin = end + 1;
    }
    return fields;
}

std::string expectedCoreLibrary(const std::string& platform) {
    if (platform == "gb" || platform == "gbc") return "Gambatte";
    if (platform == "gba") return "mGBA";
    if (platform == "nes") return "FCEUmm";
    if (platform == "snes") return "Snes9x";
    if (platform == "genesis") return "Genesis Plus GX";
    if (platform == "ngp" || platform == "ngpc") return "Beetle NeoPop";
    return {};
}

bool validCoreMapping(const std::string& platform,
                      const std::string& coreFile,
                      const std::string& coreLibrary) {
    const auto* spec = platformForDirectory(platform);
    return spec && spec->platform == platform && platform != "arcade" &&
        coreLibrary == expectedCoreLibrary(platform) &&
        std::any_of(spec->coreFiles.begin(), spec->coreFiles.end(),
            [&](const char* file) { return coreFile == file; });
}

std::vector<CheatCatalogEntry> defaultCatalog(
    const std::filesystem::path& cheatDataRoot,
    std::filesystem::path& bundleRoot,
    bool& ready) {
    ready = false;
    std::vector<CheatCatalogEntry> result;
    bundleRoot = cheatDataRoot / GameAssistanceCatalogTrust::kCatalogDirectory;
    const auto catalogPath = bundleRoot / "catalog.tsv";
    const auto blobPath = bundleRoot / "cheats.bin";
    std::error_code error;
    const auto catalogBytes = std::filesystem::file_size(catalogPath, error);
    if (error || catalogBytes == 0 || catalogBytes > 4U * 1024U * 1024U)
        return result;
    std::ifstream catalogInput(catalogPath, std::ios::binary);
    if (!catalogInput) return result;
    const std::string catalogText((std::istreambuf_iterator<char>(catalogInput)),
                                  std::istreambuf_iterator<char>());
    if (catalogInput.bad() ||
        sha256Text(catalogText) != GameAssistanceCatalogTrust::kCatalogSha256)
        return result;

    const auto blobBytes = std::filesystem::file_size(blobPath, error);
    if (error || blobBytes != GameAssistanceCatalogTrust::kBlobBytes)
        return result;

    std::istringstream lines(catalogText);
    std::string line;
    std::map<std::string, std::string> metadata;
    if (!std::getline(lines, line) || line != "KIDDOS_GAME_ASSISTANCE_CATALOG_V1")
        return result;
    while (std::getline(lines, line)) {
        if (line.empty() || line.front() == '#') break;
        const auto equals = line.find('=');
        if (equals == std::string::npos || equals == 0 ||
            !metadata.emplace(line.substr(0, equals),
                              line.substr(equals + 1)).second)
            return {};
    }
    std::uint64_t declaredBlobBytes = 0, declaredEntries = 0;
    if (metadata["upstream"] != "libretro/libretro-database" ||
        metadata["upstream_commit"] != GameAssistanceCatalogTrust::kUpstreamCommit ||
        metadata["blob_sha256"] != GameAssistanceCatalogTrust::kBlobSha256 ||
        !parseUnsigned(metadata["blob_bytes"], declaredBlobBytes) ||
        declaredBlobBytes != GameAssistanceCatalogTrust::kBlobBytes ||
        !parseUnsigned(metadata["entry_count"], declaredEntries) ||
        declaredEntries != GameAssistanceCatalogTrust::kEntryCount)
        return {};

    std::set<std::string> uniqueSources;
    while (std::getline(lines, line)) {
        if (line.empty() || line.front() == '#') continue;
        const auto fields = splitTabs(line);
        if (fields.size() != 11) return {};
        CheatCatalogEntry entry;
        std::uint64_t size = 0, offset = 0, length = 0;
        if (!parseUnsigned(fields[2], size) || size == 0 ||
            !isHex(fields[1], 32) || !isHex(fields[3], 40) ||
            !parseUnsigned(fields[7], offset) ||
            !parseUnsigned(fields[8], length) || length == 0 ||
            length > 8U * 1024U * 1024U ||
            offset > GameAssistanceCatalogTrust::kBlobBytes ||
            length > GameAssistanceCatalogTrust::kBlobBytes - offset ||
            !isHex(fields[9], 64))
            return {};
        std::uint64_t end = 0;
        if (offset > std::numeric_limits<std::uint64_t>::max() - length)
            return {};
        end = offset + length;
        if (end > GameAssistanceCatalogTrust::kBlobBytes ||
            !validCoreMapping(fields[0], fields[4], fields[5]))
            return {};
        if (!percentDecode(fields[6], entry.title) || entry.title.empty() ||
            !percentDecode(fields[10], entry.sourceFile) ||
            entry.sourceFile.empty() || entry.sourceFile.front() == '/' ||
            entry.sourceFile.rfind("cht/", 0) != 0)
            return {};
        std::istringstream sourceParts(entry.sourceFile);
        std::string sourcePart;
        while (std::getline(sourceParts, sourcePart, '/'))
            if (sourcePart.empty() || sourcePart == "." || sourcePart == "..")
                return {};
        entry.platform = fields[0];
        entry.md5 = fields[1];
        entry.romSize = size;
        entry.romSha1 = fields[3];
        entry.coreFile = fields[4];
        entry.coreLibrary = fields[5];
        entry.cheatOffset = offset;
        entry.cheatLength = length;
        entry.cheatSha256 = fields[9];
        const std::string unique = entry.platform + "\n" + entry.md5 + "\n" +
                                   entry.sourceFile;
        if (!uniqueSources.insert(unique).second) return {};
        result.push_back(std::move(entry));
    }
    if (result.size() != GameAssistanceCatalogTrust::kEntryCount)
        return {};
    ready = true;
    return result;
}

bool readCheatText(const std::filesystem::path& cheatDataRoot,
                   const std::filesystem::path& bundleRoot,
                   const CheatCatalogEntry& entry,
                   std::string& text) {
    std::ifstream input;
    if (!entry.cheatFile.empty()) {
        const auto file = entry.cheatFile.is_absolute()
            ? entry.cheatFile : cheatDataRoot / entry.cheatFile;
        input.open(file, std::ios::binary);
    } else {
        if (entry.cheatLength == 0 || entry.cheatLength > 8U * 1024U * 1024U)
            return false;
        input.open(bundleRoot / "cheats.bin", std::ios::binary);
        if (!input) return false;
        input.seekg(static_cast<std::streamoff>(entry.cheatOffset), std::ios::beg);
        if (!input) return false;
    }
    if (!input) return false;
    if (!entry.cheatFile.empty()) {
        std::error_code error;
        const auto file = entry.cheatFile.is_absolute()
            ? entry.cheatFile : cheatDataRoot / entry.cheatFile;
        const auto bytes = std::filesystem::file_size(file, error);
        if (error || bytes == 0 || bytes > 8U * 1024U * 1024U) return false;
        text.resize(static_cast<std::size_t>(bytes));
        input.read(text.data(), static_cast<std::streamsize>(text.size()));
        if (!input || static_cast<std::size_t>(input.gcount()) != text.size())
            return false;
    } else {
        text.resize(static_cast<std::size_t>(entry.cheatLength));
        input.read(text.data(), static_cast<std::streamsize>(text.size()));
        if (!input || static_cast<std::uint64_t>(input.gcount()) != entry.cheatLength)
            return false;
    }
    return entry.cheatSha256.empty() ||
           sha256Text(text) == entry.cheatSha256;
}

std::string checksumFile(const std::filesystem::path& path,
                         const char* command, std::size_t digestLength) {
    int descriptors[2]{};
    if (pipe(descriptors) != 0) return {};
    const pid_t child = fork();
    if (child < 0) {
        close(descriptors[0]);
        close(descriptors[1]);
        return {};
    }
    if (child == 0) {
        close(descriptors[0]);
        if (dup2(descriptors[1], STDOUT_FILENO) < 0) _exit(126);
        close(descriptors[1]);
        execlp(command, command, "--", path.c_str(),
               static_cast<char*>(nullptr));
        _exit(127);
    }
    close(descriptors[1]);
    std::string line;
    std::array<char, 128> buffer{};
    ssize_t count = 0;
    while ((count = read(descriptors[0], buffer.data(), buffer.size())) > 0) {
        line.append(buffer.data(), static_cast<std::size_t>(count));
        if (line.size() > 256) break;
    }
    close(descriptors[0]);
    int status = 0;
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
        line.size() < digestLength)
        return {};
    const std::string digest = line.substr(0, digestLength);
    if (!std::all_of(digest.begin(), digest.end(),
            [](unsigned char c) { return std::isxdigit(c) != 0; }))
        return {};
    std::string lower = digest;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower;
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::uint64_t stableHash(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    return hash;
}

std::string hashText(std::uint64_t value) {
    std::ostringstream output;
    output << std::hex << value;
    return output.str();
}

std::string decodeEntities(std::string value) {
    const std::pair<const char*, const char*> entities[] = {
        {"&amp;", "&"}, {"&quot;", "\""}, {"&#39;", "'"},
        {"&apos;", "'"}, {"&lt;", "<"}, {"&gt;", ">"}
    };
    for (const auto& entity : entities) {
        std::size_t at = 0;
        while ((at = value.find(entity.first, at)) != std::string::npos) {
            value.replace(at, std::char_traits<char>::length(entity.first),
                          entity.second);
            at += std::char_traits<char>::length(entity.second);
        }
    }
    return value;
}

std::string quotedValue(const std::string& value) {
    const auto first = value.find('"');
    const auto last = value.rfind('"');
    if (first == std::string::npos || last <= first) return {};
    std::string decoded;
    bool escaped = false;
    for (std::size_t index = first + 1; index < last; ++index) {
        const char c = value[index];
        if (escaped) {
            decoded.push_back(c);
            escaped = false;
        } else if (c == '\\') {
            escaped = true;
        } else {
            decoded.push_back(c);
        }
    }
    if (escaped) decoded.push_back('\\');
    return decodeEntities(decoded);
}

bool isRecommended(const std::string& description) {
    std::string lower = description;
    std::transform(lower.begin(), lower.end(), lower.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const char* terms[] = {"invincib", "infinite", "unlimited", "never lose",
                           "can't lose", "cannot lose"};
    return std::any_of(std::begin(terms), std::end(terms),
        [&](const char* term) { return lower.find(term) != std::string::npos; });
}

std::string escapeConfig(const std::string& value) {
    std::string result;
    result.reserve(value.size());
    for (char c : value) {
        if (c == '\\' || c == '"') result.push_back('\\');
        result.push_back(c);
    }
    return result;
}

bool writeAtomic(const std::filesystem::path& path,
                 const std::string& content) {
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temporary = path;
    temporary += ".tmp-" + std::to_string(static_cast<long long>(getpid()));
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        output << content;
        output.flush();
        if (!output) {
            std::filesystem::remove(temporary, error);
            return false;
        }
    }
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary, error);
        return false;
    }
    return true;
}

bool pathRelativeTo(const std::filesystem::path& root,
                    const std::filesystem::path& path,
                    std::filesystem::path& relative) {
    std::error_code error;
    const auto canonicalRoot = std::filesystem::weakly_canonical(root, error);
    if (error) return false;
    const auto canonicalPath = std::filesystem::weakly_canonical(path, error);
    if (error) return false;
    relative = canonicalPath.lexically_relative(canonicalRoot);
    if (relative.empty() || relative.is_absolute()) return false;
    for (const auto& part : relative)
        if (part == "..") return false;
    return true;
}

std::string canonicalPlatformForRom(
    const std::filesystem::path& romRoot,
    const std::filesystem::path& rom) {
    std::filesystem::path relative;
    if (!pathRelativeTo(romRoot, rom, relative) || relative.empty() ||
        (relative.has_parent_path() &&
         relative.parent_path().has_parent_path()))
        return {};
    const auto* spec = platformForDirectory(relative.begin()->string());
    if (!spec || std::string(spec->platform) == "arcade") return {};
    std::string extension = rom.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return supportsExtension(*spec, extension) ? spec->platform : std::string{};
}

} // namespace

GameAssistanceStore::GameAssistanceStore(
    std::filesystem::path configRoot,
    std::filesystem::path cheatDataRoot,
    std::filesystem::path romRoot)
    : configRoot_(std::move(configRoot)),
      cheatDataRoot_(std::move(cheatDataRoot)),
      bundleRoot_(),
      romRoot_(std::move(romRoot)),
      catalog_(defaultCatalog(cheatDataRoot_, bundleRoot_, catalogReady_)) {}

GameAssistanceStore::GameAssistanceStore(
    std::filesystem::path configRoot,
    std::filesystem::path cheatDataRoot,
    std::filesystem::path romRoot,
    std::vector<CheatCatalogEntry> catalog)
    : configRoot_(std::move(configRoot)),
      cheatDataRoot_(std::move(cheatDataRoot)),
      bundleRoot_(cheatDataRoot_ / GameAssistanceCatalogTrust::kCatalogDirectory),
      romRoot_(std::move(romRoot)),
      catalog_(std::move(catalog)) {}

bool GameAssistanceStore::easyMode() const {
    std::ifstream input(configRoot_ / "easy-mode.conf");
    std::string header, value;
    return std::getline(input, header) && header == "KIDDOS_EASY_MODE_V1" &&
           std::getline(input, value) && value == "ON";
}

bool GameAssistanceStore::catalogReady() const {
    return catalogReady_;
}

bool GameAssistanceStore::setEasyMode(bool enabled) const {
    return writeAtomic(configRoot_ / "easy-mode.conf",
        std::string("KIDDOS_EASY_MODE_V1\n") + (enabled ? "ON\n" : "OFF\n"));
}

bool GameAssistanceStore::toggleEasyMode() const {
    return setEasyMode(!easyMode());
}

bool GameAssistanceStore::setGameEnabled(
    const std::filesystem::path& rom, bool enabled) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    return writeAtomic(gameEnabledPath(id),
        std::string("KIDDOS_GAME_ASSISTANCE_ENABLED_V1\n") +
        (enabled ? "ON\n" : "OFF\n"));
}

bool GameAssistanceStore::toggleGameEnabled(
    const std::filesystem::path& rom) const {
    bool enabled = false;
    if (!loadGameEnabled(rom, enabled)) return false;
    return setGameEnabled(rom, !enabled);
}

std::string GameAssistanceStore::md5File(
    const std::filesystem::path& path) {
    return checksumFile(path, "md5sum", 32);
}

std::string GameAssistanceStore::sha1File(
    const std::filesystem::path& path) {
    return checksumFile(path, "sha1sum", 40);
}

bool GameAssistanceStore::parseCheatFile(
    const std::filesystem::path& path,
    std::vector<CheatOption>& cheats) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    if (file.bad()) return false;
    return parseCheatText(text, cheats);
}

bool GameAssistanceStore::parseCheatText(
    const std::string& text,
    std::vector<CheatOption>& cheats) {
    std::istringstream input(text);
    std::map<std::size_t, std::pair<std::string, std::string>> parsed;
    std::string line;
    std::size_t count = 0;
    while (std::getline(input, line)) {
        const auto equal = line.find('=');
        if (equal == std::string::npos) continue;
        const std::string key = trim(line.substr(0, equal));
        const std::string value = trim(line.substr(equal + 1));
        if (key == "cheats") {
            try { count = static_cast<std::size_t>(std::stoul(value)); }
            catch (...) { return false; }
            continue;
        }
        if (key.rfind("cheat", 0) != 0) continue;
        const auto suffix = key.find('_', 5);
        if (suffix == std::string::npos) continue;
        std::size_t index = 0;
        try { index = static_cast<std::size_t>(std::stoul(key.substr(5, suffix - 5))); }
        catch (...) { continue; }
        if (index >= 10000) return false;
        auto& fields = parsed[index];
        const std::string kind = key.substr(suffix + 1);
        if (kind == "desc") fields.first = quotedValue(value);
        else if (kind == "code") fields.second = quotedValue(value);
    }
    if (input.bad() || count == 0 || count > 10000) return false;
    std::vector<CheatOption> result;
    result.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const auto found = parsed.find(index);
        if (found == parsed.end() || found->second.first.empty() ||
            found->second.second.empty() ||
            found->second.second.find('?') != std::string::npos)
            continue;
        CheatOption cheat;
        cheat.description = found->second.first;
        cheat.code = found->second.second;
        cheat.id = hashText(stableHash(cheat.description + "\n" + cheat.code));
        cheat.recommended = isRecommended(cheat.description);
        result.push_back(std::move(cheat));
    }
    if (result.empty()) return false;
    cheats = std::move(result);
    return true;
}

std::string GameAssistanceStore::identity(
    const std::filesystem::path& rom) const {
    std::filesystem::path relative;
    if (!pathRelativeTo(romRoot_, rom, relative)) return {};
    return hashText(stableHash(relative.generic_string()));
}

std::filesystem::path GameAssistanceStore::selectionsPath(
    const std::string& id) const {
    return configRoot_ / "games" / (id + ".conf");
}

std::filesystem::path GameAssistanceStore::gameEnabledPath(
    const std::string& id) const {
    return configRoot_ / "games" / (id + ".enabled");
}

bool GameAssistanceStore::loadGameEnabled(
    const std::filesystem::path& rom, bool& enabled) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    const auto path = gameEnabledPath(id);
    std::ifstream input(path);
    if (!input) {
        std::error_code error;
        if (std::filesystem::exists(path, error) || error) return false;
        // Existing per-game cheat selections predate the game-level switch.
        // Default On to retain their previous effective behavior.
        enabled = true;
        return true;
    }
    std::string header, value, extra;
    if (!std::getline(input, header) ||
        header != "KIDDOS_GAME_ASSISTANCE_ENABLED_V1" ||
        !std::getline(input, value) || (value != "ON" && value != "OFF") ||
        std::getline(input, extra) || !input.eof())
        return false;
    enabled = value == "ON";
    return true;
}

bool GameAssistanceStore::gameForRom(
    const std::filesystem::path& rom, AssistanceGame& game) const {
    const std::string platform = canonicalPlatformForRom(romRoot_, rom);
    if (platform.empty()) return false;
    std::error_code sizeError;
    const auto romSize = std::filesystem::file_size(rom, sizeError);
    if (sizeError || romSize == 0) return false;
    const bool hasSha1CatalogEntry = std::any_of(
        catalog_.begin(), catalog_.end(), [&](const CheatCatalogEntry& entry) {
            return entry.platform == platform && !entry.romSha1.empty();
        });
    const std::string digest = hasSha1CatalogEntry
        ? sha1File(rom) : md5File(rom);
    if (digest.empty()) return false;
    AssistanceGame result;
    std::set<std::string> cheatIds;
    bool found = false;
    for (const auto& entry : catalog_) {
        const std::string& expectedDigest = entry.romSha1.empty()
            ? entry.md5 : entry.romSha1;
        if (digest != expectedDigest || platform != entry.platform ||
            (entry.romSize != 0 && romSize != entry.romSize))
            continue;
        std::string cheatText;
        std::vector<CheatOption> parsedCheats;
        if (!readCheatText(cheatDataRoot_, bundleRoot_, entry, cheatText) ||
            !parseCheatText(cheatText, parsedCheats))
            return false;
        if (!found) {
            result.title = entry.title;
            result.platform = entry.platform;
            result.md5 = entry.md5;
            result.coreLibrary = entry.coreLibrary;
            result.coreFile = entry.coreFile;
            found = true;
        }
        for (auto& cheat : parsedCheats)
            if (cheatIds.insert(cheat.id).second)
                result.cheats.push_back(std::move(cheat));
    }
    if (!found || result.cheats.empty()) return false;
    if (!loadGameEnabled(rom, result.enabled)) return false;
    std::vector<std::string> enabled;
    if (!loadSelections(rom, enabled)) return false;
    const std::set<std::string> enabledSet(enabled.begin(), enabled.end());
    for (auto& cheat : result.cheats)
        cheat.enabled = enabledSet.count(cheat.id) > 0;
    game = std::move(result);
    return true;
}

std::vector<CheatOption> GameAssistanceStore::cheatsForRom(
    const std::filesystem::path& rom, AssistanceFilter filter) const {
    AssistanceGame game;
    if (!gameForRom(rom, game)) return {};
    std::vector<CheatOption> filtered;
    for (const auto& cheat : game.cheats) {
        if (filter == AssistanceFilter::Recommended && !cheat.recommended)
            continue;
        if (filter == AssistanceFilter::Enabled && !cheat.enabled)
            continue;
        filtered.push_back(cheat);
    }
    std::stable_sort(filtered.begin(), filtered.end(),
        [](const CheatOption& left, const CheatOption& right) {
            return left.recommended && !right.recommended;
        });
    return filtered;
}

bool GameAssistanceStore::loadSelections(
    const std::filesystem::path& rom, std::vector<std::string>& ids) const {
    ids.clear();
    const auto id = identity(rom);
    if (id.empty()) return false;
    std::ifstream input(selectionsPath(id));
    if (!input) {
        std::error_code error;
        return !std::filesystem::exists(selectionsPath(id), error) && !error;
    }
    std::string line;
    if (!std::getline(input, line) || line != "KIDDOS_GAME_ASSISTANCE_V1")
        return false;
    while (std::getline(input, line)) {
        if (line.rfind("cheat=", 0) != 0) return false;
        const std::string value = line.substr(6);
        if (value.empty() || value.size() > 32) return false;
        ids.push_back(value);
    }
    return input.eof();
}

bool GameAssistanceStore::saveSelections(
    const std::filesystem::path& rom,
    const std::vector<std::string>& ids) const {
    const auto id = identity(rom);
    if (id.empty()) return false;
    std::ostringstream content;
    content << "KIDDOS_GAME_ASSISTANCE_V1\n";
    for (const auto& cheat : ids) content << "cheat=" << cheat << '\n';
    return writeAtomic(selectionsPath(id), content.str());
}

bool GameAssistanceStore::setCheatEnabled(
    const std::filesystem::path& rom,
    const std::string& cheatId, bool enabled) const {
    AssistanceGame game;
    if (!gameForRom(rom, game)) return false;
    if (std::none_of(game.cheats.begin(), game.cheats.end(),
            [&](const CheatOption& cheat) { return cheat.id == cheatId; }))
        return false;
    std::vector<std::string> ids;
    if (!loadSelections(rom, ids)) return false;
    const auto found = std::find(ids.begin(), ids.end(), cheatId);
    if (enabled && found == ids.end()) ids.push_back(cheatId);
    if (!enabled && found != ids.end()) ids.erase(found);
    return saveSelections(rom, ids);
}

bool GameAssistanceStore::toggleCheat(
    const std::filesystem::path& rom,
    const std::string& cheatId) const {
    AssistanceGame game;
    if (!gameForRom(rom, game)) return false;
    const auto found = std::find_if(game.cheats.begin(), game.cheats.end(),
        [&](const CheatOption& cheat) { return cheat.id == cheatId; });
    return found != game.cheats.end() &&
           setCheatEnabled(rom, cheatId, !found->enabled);
}

AssistanceLaunch GameAssistanceStore::prepareLaunch(
    const std::filesystem::path& rom,
    const std::filesystem::path& core) const {
    AssistanceLaunch launch;
    AssistanceGame game;
    if (!gameForRom(rom, game))
        return launch;
    const auto entry = std::find_if(catalog_.begin(), catalog_.end(),
        [&](const CheatCatalogEntry& candidate) {
            return candidate.md5 == game.md5 &&
                   candidate.platform == game.platform &&
                   candidate.coreFile == game.coreFile;
        });
    if (entry == catalog_.end() ||
        core.filename().string() != entry->coreFile)
        return launch;
    const std::string id = identity(rom);
    if (id.empty()) return launch;

    launch.databasePath = configRoot_ / "autoload" / id;
    const auto coreDirectory = launch.databasePath / game.coreLibrary;
    const auto autoFile = coreDirectory / (rom.stem().string() + ".cht");
    std::error_code error;
    std::filesystem::create_directories(coreDirectory, error);
    if (error) return {};

    std::ostringstream text;
    text << "cheats = " << game.cheats.size() << "\n\n";
    const bool easyModeEnabled = easyMode();
    const bool gameEnabled = game.enabled;
    const bool assistanceEnabled = easyModeEnabled && gameEnabled;
    bool selected = false;
    for (std::size_t index = 0; index < game.cheats.size(); ++index) {
        const auto& cheat = game.cheats[index];
        text << "cheat" << index << "_desc = \""
             << escapeConfig(cheat.description) << "\"\n"
             << "cheat" << index << "_code = \""
             << escapeConfig(cheat.code) << "\"\n"
             << "cheat" << index << "_enable = "
             << (cheat.enabled && assistanceEnabled ? "true" : "false")
             << "\n\n";
        selected = selected || cheat.enabled;
    }
    if (!writeAtomic(autoFile, text.str())) return {};
    launch.compatible = true;
    launch.applyAfterLoad = assistanceEnabled && selected;
    return launch;
}

} // namespace KiddosGames
