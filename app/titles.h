// What a retro game's file name says: its title, its region, the name of its box art, and whether it is a game at all. The rules are those of VeyAmux
// for Linux (GameLibrary.cpp), so that the same folders show the same games on both. Box art and its names: libretro-thumbnails.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>

namespace vey::titles {

bool bios(const std::string &file);                    // a BIOS file or an add-on's (syscard3.pce, "[BIOS] ...", SGB1.sfc, neogeo.zip): no game
bool biosFolder(const std::string &folder);            // a folder's own name: what lies in it are no games
std::string display(const std::string &stem);          // "Legend of Zelda, The - Link's Awakening (USA)" -> "The Legend of Zelda - Link's Awakening"
int disc(const std::string &stem, std::string &rest);  // the number in "(Disc 2)" and the name without it; 0: none

std::vector<std::string> collections(const std::string &system);          // where libretro has the system's box art ("Nintendo - Game Boy"), the best first
std::string artFile(const std::string &name);          // as libretro names a file
std::string artFor(const std::string &stem, const std::vector<std::string> &names);       // the one of `names` that is this game's ("": none)
std::vector<std::string> artNames(const std::string &answer);             // from the thumbnail server's page, or GitHub's list of files
std::string artTree(const std::string &answer);        // where in GitHub's list of a collection the box art lies

struct Arcade { std::string title; bool bios = false; };
std::map<std::string, Arcade> arcade(const std::string &table);           // a set's short name -> what it is
std::string arcadeTable(const std::string &dat);       // FinalBurn Neo's own list, made small: name, title, "b" for what is no game

}  // namespace vey::titles
