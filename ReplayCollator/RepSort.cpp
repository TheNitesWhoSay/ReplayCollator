#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdio.h>
#include <string>
#include <unordered_map>
#include <vector>
#include "reflect.h"
#include "json.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "portable_file_dialogs.h"
#undef RGB

struct CommandResult
{
    int result = 0;
    std::string output = "";
};

class Command
{
    static_assert(sizeof(char) == 1, "Char must be size 1");
    static constexpr std::size_t bufferSize = 4096;
    static inline char buffer[bufferSize] {};

    FILE* stream = NULL;

    Command(FILE* stream) : stream(stream) {};

    std::string readOutputToString()
    {
        std::string str {};
        std::size_t bytesRead = 0;
        do
        {
            bytesRead = std::fread(buffer, sizeof(char), sizeof(buffer)/sizeof(char), stream);
            if ( bytesRead > 0 )
                str.append(&Command::buffer[0], bytesRead);
        }
        while ( bytesRead == bufferSize );

        while ( !str.empty() && str.back() == '\0' )
            str.pop_back();

        return str;
    }

    int close()
    {
        if ( stream == NULL )
            return 0;

        int result = _pclose(stream);
        stream = NULL;
        return result;
    }

public:
    operator bool() const { return stream != NULL; }

    static std::optional<CommandResult> run(const std::wstring & command)
    {
        Command c(_wpopen(command.c_str(), L"rb"));
        if ( !c )
            return std::nullopt;
        
        std::string output = c.readOutputToString();
        int result = c.close();
        return CommandResult {
            .result = result,
            .output = std::move(output)
        };
    }

    ~Command()
    {
        if ( stream != NULL )
            _pclose(stream);
    }
};

std::optional<CommandResult> getRawReplayData(const std::filesystem::path & scRepPath, const std::filesystem::path & replayFilePath)
{
    const std::wstring command = scRepPath.wstring() + L" -mapDataHash \"sha512\" -indent=false \"" + replayFilePath.wstring() + L"\"";
    return Command::run(command);
}

struct ScRepReplayData
{
    struct Header
    {
        struct Engine
        {
            std::string Name;
            int ID;
            std::string ShortName;
        
            REFLECT(Engine, Name, ID, ShortName)
        };

        struct Speed
        {
            std::string Name;
            int ID;

            REFLECT(Speed, Name, ID)
        };

        struct Type
        {
            std::string Name;
            int ID;
            std::string ShortName;

            REFLECT(Type, Name, ID, ShortName)
        };

        struct Player
        {
            struct Type
            {
                std::string Name;
                int ID;

                REFLECT(Type, Name, ID)
            };

            struct Race
            {
                std::string Name;
                int ID;
                std::string ShortName;
                int Letter;

                REFLECT(Race, Name, ID, ShortName, Letter)
            };

            struct Color
            {
                std::string Name;
                int ID;
                int RGB;

                REFLECT(Color, Name, ID, RGB)
            };

            int SlotID;
            int ID;
            Type Type;
            Race Race;
            int Team;
            std::string Name;
            Color Color;
            bool Observer;

            REFLECT(Player, SlotID, ID, Type, Race, Team, Name, Color, Observer)
        };

        Engine Engine;
        std::string Version;
        int Frames;
        std::string StartTime;
        std::string Title;
        int MapWidth;
        int MapHeight;
        int AvailSlotsCount;
        Speed Speed;
        Type Type;
        int SubType;
        std::string Host;
        std::string Map;
        std::vector<Player> Players;

        REFLECT(Header, Engine, Version, Frames, StartTime, Title, MapWidth, MapHeight, AvailSlotsCount, Speed, Type, SubType, Host, Map, Players)
    };

    struct Limits
    {
        int units;

        REFLECT(Limits, units)
    };

    struct Computed
    {
        struct ChatCmds
        {
            struct Type
            {
                int ID;
                std::string Name;

                REFLECT(Type, ID, Name)
            };

            int Frame;
            std::string Message;
            int PlayerID;
            int SenderSlotID;
            Type Type;

            REFLECT(ChatCmds, Frame, Message, PlayerID, SenderSlotID, Type)
        };

        struct LeaveGameCmds
        {
            struct Reason
            {
                int ID;
                std::string Name;

                REFLECT(Reason, ID, Name)
            };

            struct Type
            {
                int ID;
                std::string Name;

                REFLECT(Type, ID, Name)
            };

            int Frame;
            int PlayerID;
            Reason Reason;
            Type Type;

            REFLECT(LeaveGameCmds, Frame, PlayerID, Reason, Type)
        };

        struct PlayerDescs
        {
            struct StartLocation
            {
                int X;
                int Y;

                REFLECT(StartLocation, X, Y)
            };
            int APM;
            int CmdCount;
            int EAPM;
            int EffectiveCmdCount;
            int LastCmdFrame;
            int PlayerID;
            int StartDirection;
            std::optional<StartLocation> StartLocation;

            REFLECT(PlayerDescs, APM, CmdCount, EAPM, EffectiveCmdCount, LastCmdFrame, PlayerID, StartDirection, StartLocation)
        };

        std::optional<std::vector<ChatCmds>> ChatCmds;
        std::optional<std::vector<LeaveGameCmds>> LeaveGameCmds;
        std::optional<std::vector<PlayerDescs>> PlayerDescs;
        std::optional<int> RepSaverPlayerID;
        int WinnerTeam;

        REFLECT(Computed, ChatCmds, LeaveGameCmds, PlayerDescs, RepSaverPlayerID, WinnerTeam)
    };

    struct Custom
    {
        std::string MapDataHash;

        REFLECT(Custom, MapDataHash)
    };

    std::optional<Header> Header;
    std::optional<Json::Object> Commands;
    std::optional<Json::Object> MapData;
    std::optional<Computed> Computed;
    std::optional<Limits> Limits;
    std::optional<Custom> Custom;

    REFLECT(ScRepReplayData, Header, Commands, MapData, Computed, Limits, Custom)
};

std::optional<ScRepReplayData> getScRepReplayData(const std::filesystem::path & scRepPath, const std::filesystem::path & replayFilePath)
{
    try {
        auto replayData = getRawReplayData(scRepPath, replayFilePath);
        if ( replayData && replayData->result == 0 && !replayData->output.empty() )
        {
            try {
                return Json::read<ScRepReplayData>(replayData->output);
            } catch ( std::exception & e ) {
                std::cout << "Json parsing failed: " << e.what() << "\n";
            }
        }
        else if ( replayData && !replayData->output.empty() )
            std::cout << "screp.exe returned failure: " << replayData->output << '\n';
    } catch ( std::exception & e ) {
        std::cout << "IO exception: " << e.what() << '\n';
    } catch ( ... ) {}
    return std::nullopt;
}

struct ReplaySummary
{
    struct Player
    {
        int id;
        int slotId;
        std::string name;
        int force;
        std::string color;
        int rgb;
        bool observer;
        int apm;
        int eapm;
        int lastActiveFrame;

        REFLECT(Player, id, slotId, name, force, color, rgb, observer, apm, eapm, lastActiveFrame)
    };

    struct Departures
    {
        int frame;
        std::string playerName;
        std::string reason;
        std::string type;

        REFLECT(Departures, frame, playerName, reason, type)
    };

    std::string mapHash;
    std::string mapName;
    std::string lobbyName;
    std::string hostName;
    std::string startTs;
    int frames;
    int speed;
    bool extendedLimits;
    std::vector<Player> players;
    std::vector<Departures> departures;
    std::map<int, std::string> chat;

    REFLECT(ReplaySummary, mapHash, mapName, lobbyName, hostName, startTs, frames, speed, extendedLimits, players, departures, chat)
};

std::optional<ReplaySummary> getReplaySummary(const std::filesystem::path & scRepPath, const std::filesystem::path & replayFilePath, bool includeChat)
{
    if ( auto parsedScRepReplayData = getScRepReplayData(scRepPath, replayFilePath) )
    {
        ScRepReplayData data = std::move(*parsedScRepReplayData);
        ReplaySummary replay {};
        replay.mapHash.swap(data.Custom->MapDataHash);
        replay.mapName.swap(data.Header->Map);
        replay.lobbyName.swap(data.Header->Title);
        replay.hostName.swap(data.Header->Host);
        replay.startTs.swap(data.Header->StartTime);
        replay.frames = data.Header->Frames;
        replay.speed = data.Header->Speed.ID;
        replay.extendedLimits = data.Limits->units > 1700;
        
        std::unordered_map<int, std::string> idToPlayerNames {};
        std::unordered_map<int, std::string> slotIdToPlayerNames {};
        for ( const auto & player : data.Header->Players )
        {
            replay.players.emplace_back(ReplaySummary::Player {
                .id = player.ID,
                .slotId = player.SlotID,
                .name = player.Name,
                .force = player.Team,
                .color = player.Color.Name,
                .rgb = player.Color.RGB,
                .observer = player.Observer
            });
            idToPlayerNames.emplace(player.ID, player.Name);
            slotIdToPlayerNames.emplace(player.SlotID, player.Name);
        }

        for ( const auto & desc : data.Computed->PlayerDescs.value() )
        {
            int id = desc.PlayerID;
            for ( auto & player : replay.players )
            {
                if ( id == player.id )
                {
                    player.apm = desc.APM;
                    player.eapm = desc.EAPM;
                    player.lastActiveFrame = desc.LastCmdFrame;
                }
            }
        }

        std::sort(replay.players.begin(), replay.players.end(), [&](const ReplaySummary::Player & lhs, const ReplaySummary::Player & rhs) {
            return lhs.observer != rhs.observer ? (!lhs.observer) : (lhs.force != rhs.force ? lhs.force < rhs.force : (lhs.slotId < rhs.slotId));
        });

        if ( data.Computed->LeaveGameCmds )
        {
            for ( const auto & departure : data.Computed->LeaveGameCmds.value() )
            {
                replay.departures.emplace_back(ReplaySummary::Departures {
                    .frame = departure.Frame,
                    .playerName = idToPlayerNames.at(departure.PlayerID),
                    .reason = departure.Reason.Name,
                    .type = departure.Type.Name
                });
            }
        }
        
        std::sort(replay.departures.begin(), replay.departures.end(), [&](const ReplaySummary::Departures & lhs, const ReplaySummary::Departures & rhs) {
            return lhs.frame != rhs.frame ? lhs.frame < rhs.frame : (lhs.playerName < rhs.playerName);
        });

        if ( includeChat && data.Computed->ChatCmds )
        {
            std::size_t totalMessages = data.Computed->ChatCmds->size();
            static const std::array<std::string, 4> observers {
                "Observer 1",
                "Observer 2",
                "Observer 3",
                "Observer 4",
            };

            for ( std::size_t i=0; i<totalMessages; ++i )
            {
                const auto & message = data.Computed->ChatCmds.value()[i];
                const auto & playerName = message.SenderSlotID >= 128 ? observers[message.SenderSlotID-128] : slotIdToPlayerNames.at(message.SenderSlotID);
                replay.chat.emplace(message.Frame, playerName + ": " + message.Message);
            }
        }

        return replay;
    }
    return std::nullopt;
}

std::int64_t framesToMs(std::int64_t frames, int speed)
{
    switch ( speed )
    {
        case 6: return frames*42; // Fastest
        case 5: return frames*48; // Faster
        case 4: return frames*56; // Fast
        case 3: return frames*67; // Normal
        case 2: return frames*83; // Slow
        case 1: return frames*111; // Slower
        case 0: return frames*167; // Slowest
        default: throw std::runtime_error("Unrecognized game speed");
    }
}

std::int64_t toGameMs(std::int64_t ms)
{
    return ms*1000/672;
}

std::string makeElapsedTimeString(std::int64_t ms)
{
    std::int64_t hours = ms/(1000*60*60);
    std::int64_t minutes = (ms - (hours*60*60*1000))/(1000*60);
    std::int64_t seconds = (ms - (hours*60*60*1000) - (minutes*60*1000))/1000;
    return (hours < 10 ? "0" : "") + std::to_string(hours) +
        (minutes < 10 ? ":0" : ":") + std::to_string(minutes) +
        (seconds < 10 ? ":0" : ":") + std::to_string(seconds);
}

std::string cleanTime(std::string isoTime)
{
    std::istringstream in{isoTime};
    std::chrono::sys_seconds tp {};
    in >> std::chrono::parse("%FT%T%z", tp);
    std::stringstream o {};
    auto t = std::chrono::system_clock::to_time_t(tp);
    o << std::put_time(std::gmtime(&t), "%FT%TZ");
    return o.str();
}

std::string getTimeSum(std::string isoTime, std::int64_t additionalMs)
{
    std::istringstream in{isoTime};
    std::chrono::sys_seconds tp {};
    in >> std::chrono::parse("%FT%T%z", tp);
    std::stringstream o {};
    auto t = std::chrono::system_clock::to_time_t(tp + std::chrono::milliseconds(additionalMs));
    o << std::put_time(std::gmtime(&t), "%FT%TZ");
    return o.str();
}

std::string getGameTimeString(int frame, int speed)
{
    return makeElapsedTimeString(toGameMs(framesToMs(frame, speed)));
}

void putHumanSummary(std::ostream & os, const ReplaySummary & summary, bool includeChat)
{
    std::int64_t elapsedTimeMs = framesToMs(summary.frames, summary.speed);
    std::int64_t elapsedGameTimeMs = toGameMs(elapsedTimeMs);

    std::string endTs = getTimeSum(summary.startTs, elapsedTimeMs);
    std::string realTime = makeElapsedTimeString(elapsedTimeMs);
    std::string gameTime = makeElapsedTimeString(elapsedGameTimeMs);

    os << "[" << cleanTime(summary.startTs) << "] " << summary.mapName << "(" << summary.mapHash.substr(0, 7) << ") - \""
        << summary.lobbyName << "\" (" << (summary.extendedLimits ? "e" : "o") << ") hosted by " << summary.hostName << "\n"
        << "[" << endTs << "] Game Time: " << gameTime << " - Real Time: " << realTime << " (" << summary.frames << " frames)\n"
        << "----\n";

    for ( const auto & player : summary.players )
    {
        if ( player.observer )
            os << "[O:" << player.slotId << "] " << player.name << "\n";
        else
            os << "[F" << player.force << ":" << player.color << "] " << player.name << " (e/APM " << player.eapm << "/" << player.apm << ")\n";
    }

    os << "Departures: ";
    bool first = true;
    for ( const auto & departure : summary.departures )
    {
        if ( first )
            first = false;
        else
            os << ", ";

        os << departure.playerName << " (" << getGameTimeString(departure.frame, summary.speed) << "-" << departure.reason << ")";
    }
    os << "\n----\n";

    if ( includeChat )
    {
        for ( const auto & message : summary.chat )
            os << "[" << getGameTimeString(message.first, summary.speed) << "] " << message.second << "\n";
    }
}

struct MapPlayerStats
{
    std::string playerName;
    int totalGames = 0;
    int afkCount = 0; // Players last action was at least 2 minutes before game end
    int dropCount = 0; // Game lasted over 10s and player dropped not as part of a drop-chain
    int rageCount = 0; // Game lasted over 10s and player quit first

    REFLECT(MapPlayerStats, playerName, totalGames, afkCount, dropCount, rageCount)
};

struct MapStats
{
    struct ReplayInstance
    {
        std::filesystem::path path;
        std::string timestamp;
    };
    std::vector<ReplayInstance> replays; // Not reflected/not included in json
    std::string mapName {};
    std::size_t totalReplays {};
    std::string firstAppearanceTs {};
    std::unordered_map<std::string, MapPlayerStats> playerStats {};

    REFLECT(MapStats, mapName, totalReplays, firstAppearanceTs, playerStats)
};

struct ReplayStats
{
    std::size_t totalReplays {};
    std::unordered_map<std::string, MapStats> mapStats {};

    REFLECT(ReplayStats, totalReplays, mapStats)
};

void putHumanStats(std::ostream & os, const ReplayStats & stats, auto filterMap)
{
    os << "Total replays in statistics: " << stats.totalReplays << "\n";
    for ( const auto & mapEntry : stats.mapStats )
    {
        std::string mapHash = mapEntry.first;
        MapStats mapStats = mapEntry.second;
        if ( filterMap(mapStats) )
        {
            os << "\n\n" << mapStats.mapName << "(" << mapHash.substr(0, 7) << ")\nTotal replays for map: " << mapStats.totalReplays << "\n";
            for ( const auto & player : mapStats.playerStats )
            {
                const std::string & playerName = player.first;
                const MapPlayerStats & playerStats = player.second;
                os << "  " << playerName << " - Games:" << playerStats.totalGames << " AfkCount:" << playerStats.afkCount << " DropCount:"
                    << playerStats.dropCount << " RageCount:" << playerStats.rageCount << '\n';
            }
        }
    }
}

void putPlayerStats(std::ostream & os, const ReplayStats & stats, auto filterMap)
{
    std::unordered_map<std::string, MapPlayerStats> netPlayerStats {};
    std::vector<MapPlayerStats> {};
    std::size_t totalReplays = 0;
    for ( const auto & mapEntry : stats.mapStats )
    {
        std::string mapHash = mapEntry.first;
        MapStats mapStats = mapEntry.second;
        if ( filterMap(mapStats) )
        {
            totalReplays += mapStats.totalReplays;
            for ( const auto & player : mapStats.playerStats )
            {
                const std::string & playerName = player.first;
                const MapPlayerStats & playerStats = player.second;
                netPlayerStats[playerName].playerName = playerName;
                netPlayerStats[playerName].totalGames += playerStats.totalGames;
                netPlayerStats[playerName].afkCount += playerStats.afkCount;
                netPlayerStats[playerName].dropCount += playerStats.dropCount;
                netPlayerStats[playerName].rageCount += playerStats.rageCount;
            }
        }
    }
    os << "Sample size: " << totalReplays << "\n"
        << "-----------\n"
        << "\tName\tGame Count\tAFK Count\tDrop Count\tRage Count\n"
        << "-----------\n";
    std::vector<MapPlayerStats> orderedPlayerStats {};
    for ( const auto & player : netPlayerStats )
    {
        const std::string & playerName = player.first;
        const MapPlayerStats & mapPlayerStats = player.second;
        orderedPlayerStats.push_back(mapPlayerStats);
    }
    std::sort(orderedPlayerStats.begin(), orderedPlayerStats.end(), [&](const MapPlayerStats & lhs, const MapPlayerStats & rhs) {
        return lhs.totalGames != rhs.totalGames ? lhs.totalGames > rhs.totalGames : lhs.playerName < rhs.playerName;
    });

    for ( const auto & playerStats : orderedPlayerStats )
    {
        os << "\t" << playerStats.playerName << "\t" << playerStats.totalGames << "\t" << playerStats.afkCount << "\t"
            << playerStats.dropCount << "\t" << playerStats.rageCount << '\n';
    }
}

void processReplayStats(const std::filesystem::path & path, const ReplaySummary & summary, ReplayStats & stats)
{
    if ( summary.frames < 256 ) // Discount games under ~10 seconds
        return;
    
    stats.mapStats[summary.mapHash].replays.push_back(MapStats::ReplayInstance{.path = path, .timestamp = cleanTime(summary.startTs)});
    stats.mapStats[summary.mapHash].mapName = summary.mapName;
    stats.mapStats[summary.mapHash].firstAppearanceTs = std::max(summary.startTs, stats.mapStats[summary.mapHash].firstAppearanceTs);
    stats.mapStats[summary.mapHash].totalReplays++;

    std::size_t lastDropFrame = 0;
    bool dropChain = false; // A drop chain commonly occurs for reasons unrelated to player presence, don't include drop chains in metrics
    for ( auto it = summary.departures.rbegin(); it != summary.departures.rend(); ++it )
    {
        if ( it->reason == "Dropped" )
        {
            if ( it->frame == lastDropFrame )
            {
                dropChain = true;
                break;
            }
            else
                lastDropFrame = it->frame;
        }
    }

    if ( !dropChain )
    {
        for ( const auto & departure : summary.departures )
        {
            if ( departure.reason == "Dropped" )
                stats.mapStats[summary.mapHash].playerStats[departure.playerName].dropCount++;
        }
    }

    for ( auto & player : summary.players )
    {
        stats.mapStats[summary.mapHash].playerStats[player.name].totalGames++;
        if ( player.lastActiveFrame + 2858 < summary.frames )
            stats.mapStats[summary.mapHash].playerStats[player.name].afkCount++;
    }

    if ( !summary.departures.empty() )
        stats.mapStats[summary.mapHash].playerStats[summary.departures.front().playerName].rageCount++;
}

bool processReplay(const std::filesystem::path & scRepPath, const std::filesystem::path & replayFilePath, ReplayStats* stats)
{
    if ( auto foundSummary = getReplaySummary(scRepPath, replayFilePath, false) )
    {
        const ReplaySummary & summary = *foundSummary;
        if ( stats != nullptr )
            processReplayStats(replayFilePath, summary, *stats);

        //putHumanSummary(std::cout, summary, false);
        return true;
    }
    return false;
}

void forFilesInDirectory(const std::filesystem::path & directory, auto user)
{
    for ( const auto & dir_entry : std::filesystem::recursive_directory_iterator{directory} )
    {
        if ( dir_entry.is_regular_file() )
            user(dir_entry.path());
    }
}

void writeStatsAndCollateReplays(const std::filesystem::path & outputDirectory, const ReplayStats & stats, auto filterMapStats)
{
    std::ofstream outPlayerStats(outputDirectory / "player_stats.txt");
    putPlayerStats(outPlayerStats, stats, filterMapStats);

    for ( const auto & mapEntry : stats.mapStats )
    {
        const std::string & mapHash = mapEntry.first;
        const MapStats & mapStats = mapEntry.second;
        if ( filterMapStats(mapStats) )
        {
            const std::string & firstAppearanceTs = cleanTime(mapStats.firstAppearanceTs);
            std::string dirName = firstAppearanceTs + " " + mapStats.mapName;
            std::replace(dirName.begin(), dirName.end(), ':', '-');
            while ( dirName.ends_with(" ") )
                dirName.pop_back();

            std::filesystem::path dirPath = outputDirectory / std::filesystem::path(dirName);
            if ( !std::filesystem::is_directory(dirPath) )
            {
                std::error_code ec {};
                if ( !std::filesystem::create_directory(dirPath, ec) )
                    std::cout << "Failed to create directory: " << dirPath << " (Err: " << ec.value() << ")\n";
            }

            if ( std::filesystem::is_directory(dirPath) )
            {
                for ( const auto & replay : mapStats.replays )
                {
                    std::string fileName = replay.timestamp;
                    std::replace(fileName.begin(), fileName.end(), ':', '-');
                    fileName += ".rep";
                    std::filesystem::copy_file(replay.path, dirPath / fileName);
                }
            }
        }
    }
}

int main()
{
    auto scRepPaths = pfd::open_file("Select screp.exe", "", {"screp.exe", "screp.exe"}).result();
    const std::string scRepPath = scRepPaths.empty() ? "" : scRepPaths.front();

    auto replayDirectory = pfd::select_folder("Select Replay Folder").result();
    if ( replayDirectory.empty() )
        return 1;

    auto outputDirectory = pfd::select_folder("Select Output Folder").result();
    if ( outputDirectory.empty() )
        return 2;
    
    int totalReplays = 0;
    ReplayStats stats {};
    forFilesInDirectory(replayDirectory, [&](std::filesystem::path filePath) {
        if ( filePath.has_extension() && filePath.extension() == ".rep" )
        {
            if ( totalReplays % 100 == 0 )
                std::cout << totalReplays << '\n';

            ++totalReplays;
            if ( !processReplay(scRepPath, filePath, &stats) )
            {
                std::wcout << L"Failed to process replay " << filePath.wstring() << L"\n";
            }
        }
    });

    std::cout << "Total replays processed: " << totalReplays << '\n';
    writeStatsAndCollateReplays(outputDirectory, stats, [&](auto mapStats) { return mapStats.mapName.find("March of Sauron") != std::string::npos; });
}