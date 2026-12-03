// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bf {
// API v1 passes detached values. Object pointers, local files and sockets
// never cross this boundary. Each hook defines its own units and command types.
struct ModExtensionEvent {
    std::map<std::string,double> numbers;
    std::map<std::string,std::string> strings;
};

class ModExtensionRuntime {
public:
    // Load only the mod explicitly selected by the operator.
    static std::unique_ptr<ModExtensionRuntime> load(const std::filesystem::path& selectedMod,
        const std::optional<std::string>& approvedDigest = std::nullopt);
    static std::string inspectDigest(const std::filesystem::path& selectedMod);
    ~ModExtensionRuntime();
    const std::string& scriptDigest() const;
    bool handles(const std::string& hook) const;
    std::vector<ModExtensionEvent> dispatch(const std::string& hook,const ModExtensionEvent& event);
    std::vector<std::string> diagnostics() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    ModExtensionRuntime();
};
}
