// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity-ng/Config.hpp"
#include "lincity-ng/Sound.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/resources.hpp"

#include <SDL3/SDL.h>
#include <iostream>
#include <stdexcept>

extern Config* configPtr;

int main(int argc, char** argv) {
  try {
    if(argc < 3) return 2;
    SDL_Init(0);
    initializeModules();
    Config config;
    configPtr = &config;
    config.appDataDir.session = std::filesystem::path(argv[1]);
    config.musicTheme.session = "test";
    const bool expectAudio = std::string(argv[2]) == "working";
    auto* green = ResourceGroup::resMap.at("Green");
    auto* tree = ResourceGroup::resMap.at("Tree");
    auto* water = ResourceGroup::resMap.at("Water");

    {
      Sound sound;
      if(sound.isAudioOpen() != expectAudio)
        throw std::runtime_error("audio availability did not match test setup");
      if(expectAudio)
        sound.playSound("Click");
    }
    if(green->sounds_loaded || tree->sounds_loaded || water->sounds_loaded)
      throw std::runtime_error("immediate shutdown left published sound groups");

    {
      Sound sound;
      for(int i = 0; i < 1000; ++i) {
        sound.setMusicVolume(i % 101);
        sound.setSoundVolume((100 - i % 101));
      }
      const auto previousTitle=sound.currentTrack.title;
      if(sound.selectMusicTheme("bad-path") || sound.selectMusicTheme("classic") ||
         config.musicTheme.get()!="test" || sound.currentTrack.title!=previousTitle)
        throw std::runtime_error("Invalid or missing theme replaced playlist");
      sound.setMusicVolume(150);
      sound.setSoundVolume(-1);
      if(config.musicVolume.get() != 100 || config.soundVolume.get() != 0)
        throw std::runtime_error("volume clamping");

      if(expectAudio) {
        for(int wait = 0; wait < 160 &&
            (sound.currentTrack.trackNumber == 0 || !water->sounds_loaded); ++wait) {
          SDL_Delay(50);
          sound.update();
        }
        if(sound.currentTrack.trackNumber != 1)
          throw std::runtime_error("finished music did not advance on main thread");
        if(green->chunks.size() != 1 || tree->chunks.size() != 1 || water->chunks.size() != 1 ||
           green->chunks.front() != tree->chunks.front() ||
           green->chunks.front() == water->chunks.front())
          throw std::runtime_error("background effects were not published to their own groups");
        for(int i = 0; i < 20; ++i) {
          sound.changeTrack(NEXT_OR_FIRST_TRACK);
          sound.enableMusic(false);
          sound.update();
          sound.enableMusic(true);
        }
        sound.setMusicVolume(45);
        sound.setSoundVolume(65);
        sound.playSound("Click");
      } else {
        sound.enableMusic(false);
        sound.enableMusic(true);
        sound.changeTrack(NEXT_TRACK);
        sound.playSound("Click");
        sound.playASound(nullptr);
        sound.update();
      }
    }
    if(!green->chunks.empty() || !tree->chunks.empty() || !water->chunks.empty() ||
       green->sounds_loaded || tree->sounds_loaded || water->sounds_loaded)
      throw std::runtime_error("shutdown left dangling sound samples");
    configPtr = nullptr;
    SDL_Quit();
    std::cout << "PASS " << (expectAudio ? "background effects, immediate shutdown, and track changes"
                                        : "missing-device controls and shutdown")
              << " with 1,000 volume changes\n";
  } catch(const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
