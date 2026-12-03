// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ai_startup.hpp"
#include "vfs.hpp"
#include <array>
namespace bf {
struct GameModInitSource {
    std::string path,bytes;
    bool included=false;
};
struct GameModDescriptor {
    std::string id,displayName,version,url,description,icon;
    std::string introMovie="Movies/intro.bik";
    std::filesystem::path directory;
    std::vector<std::string> modPaths;
    std::array<std::string,6> music{};
    std::vector<AiStartupCommand> initCommands;
    // Successful original raw reads in execution order. Setup saves this mod
    // init CRC then restores it before level loading (0x5e0644/0x5dfec8).
    std::vector<GameModInitSource> initSources;
    std::vector<AiStartupDiagnostic> diagnostics;
    // Commands verified absent from the original Mac registry: retail reports
    // them and continues. Distinct from supported behavior not yet implemented.
    std::vector<AiStartupDiagnostic> originalConsoleWarnings;
};
class GameModActivation {
    std::filesystem::path dataDirectory_;
    GameModDescriptor mod_;
    std::vector<std::filesystem::path> roots_;
    friend class GameModCatalog;
    void registerLevelDirectory(Vfs&,const std::string& modPath)const;
public:
    const GameModDescriptor& mod()const{return mod_;}
    const std::filesystem::path& dataDirectory()const{return dataDirectory_;}
    const std::vector<std::filesystem::path>& searchRoots()const{return roots_;}
    std::vector<std::filesystem::path> levelArchives()const;
    void mountShared(Vfs&)const;
    void mountLevelFiles(Vfs&,const std::filesystem::path&)const;
    void mountLevel(Vfs&,const std::filesystem::path&)const;
    std::filesystem::path resolveFile(const std::string&)const;
};
class GameModCatalog {
    std::filesystem::path dataDirectory_;
    std::vector<GameModDescriptor> mods_;
public:
    static GameModCatalog discover(const std::filesystem::path& dataDirectory);
    const std::vector<GameModDescriptor>& mods()const{return mods_;}
    GameModActivation activate(const std::string& id)const;
    std::string serverInfoPicture(const Vfs&,const std::string& reportedMod)const;
};
// Case-insensitive original virtual path spelling on case-sensitive hosts.
// Returns an empty path when no installed file/directory matches.
std::filesystem::path gameModFile(const std::filesystem::path& root,const std::string& name);
}
