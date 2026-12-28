// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity-ng/Config.hpp"
#include "lincity-ng/AudioMix.hpp"
#include "lincity-ng/Sound.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/resources.hpp"
#include "lincity/init_game.hpp"
#include "lincity/world.hpp"

#include <SDL3/SDL.h>
#include <cmath>
#include <iostream>
#include <stdexcept>

extern Config* configPtr;

struct SoundMixChecks {
  static void checkTrack(MIX_Track* track, float expected, const char* message) {
    if(!track || std::abs(MIX_GetTrackGain(track)-expected)>1e-5f)
      throw std::runtime_error(message);
  }
  static void music(Sound& sound, int volume) {
    checkTrack(sound.musicTrack,AudioMix::musicGain(volume),"Music gain was not applied");
  }
  static void effect(Sound& sound, int volume, float emphasis=1.f) {
    checkTrack(sound.soundTrack,AudioMix::effectGain(volume,emphasis),"Effect gain was not applied");
  }
  static void placement(Sound& sound, int volume) {
    if(!sound.waves.count("Build"))
      throw std::runtime_error("Global placement sound missing");
    sound.playPlacementSound();
    effect(sound,volume);
  }
  static void inspection(Sound& sound, const MapTile& tile, MIX_Audio* expected, int volume, float emphasis) {
    MIX_StopTrack(sound.soundTrack,0);
    MIX_SetTrackAudio(sound.soundTrack,nullptr);
    sound.playSound(tile);
    if(!expected || MIX_GetTrackAudio(sound.soundTrack)!=expected)
      throw std::runtime_error("Inspection did not select the correct audio sample");
    effect(sound,volume,emphasis);
  }
  static void inspections(Sound& sound, int volume) {
    auto world=new_barren_city(50);
    world->total_money=1000000;
    world->buildConstruction(cityHallGroup,{20,20});
    const auto* hall=world->map({20,20});
    auto* building=hall->reportingConstruction;
    const auto fallback=sound.waves.find("Click");
    if(fallback==sound.waves.end()) throw std::runtime_error("Missing generic inspection cue");
    // The fixture has no City Hall sample: exercise the actual query path
    // on both the root and a child tile, including an absent sound group.
    inspection(sound,*hall,fallback->second,volume,.65f);
    inspection(sound,*world->map({21,21}),fallback->second,volume,.65f);
    auto* original=building->soundGroup;
    building->soundGroup=nullptr;
    inspection(sound,*hall,fallback->second,volume,.65f);
    // Explicitly assigned samples must still take precedence over fallback.
    building->soundGroup=ResourceGroup::resMap.at("Green");
    inspection(sound,*hall,building->soundGroup->chunks.front(),volume,1.f);
    building->soundGroup=original;
  }
  static void rain(Sound& sound, int volume, float intensity) {
    checkTrack(sound.rainTrack,AudioMix::rainGain(volume,intensity),"Rain gain was not applied");
  }
};

int main(int argc, char** argv) {
  try {
    if(argc < 3) return 2;
    SDL_Init(0);
    initializeModules();
    Config config;
    if(config.musicVolume.get()!=AudioMix::defaultMusicVolume ||
       config.soundVolume.get()!=AudioMix::defaultSoundVolume)
      throw std::runtime_error("Incorrect new-install audio defaults");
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
      if(expectAudio) {
        SoundMixChecks::music(sound,config.musicVolume.get());
        SoundMixChecks::effect(sound,config.soundVolume.get());
        sound.playSound("Click");
      }
    }
    if(green->sounds_loaded || tree->sounds_loaded || water->sounds_loaded)
      throw std::runtime_error("immediate shutdown left published sound groups");

    {
      Sound sound;
      for(int i = 0; i < 1000; ++i) {
        sound.setMusicVolume(i % 101);
        sound.setSoundVolume((100 - i % 101));
        if(expectAudio) {
          SoundMixChecks::music(sound,config.musicVolume.get());
          SoundMixChecks::effect(sound,config.soundVolume.get());
        }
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
        sound.playSound("Click", .35f);
        SoundMixChecks::effect(sound,65,.35f);
        sound.setSoundVolume(80);
        SoundMixChecks::effect(sound,80,.35f);
        SoundMixChecks::placement(sound,80);
        SoundMixChecks::inspections(sound,80);
        sound.playASound(green->chunks.front());
        SoundMixChecks::effect(sound,80);
        sound.changeTrack(NEXT_OR_FIRST_TRACK);
        SoundMixChecks::music(sound,45);

        // Allow the real rain loop to reach a steady gain on the dummy device.
        sound.setRainAmbience(.42f);
        for(int i=0;i<7;++i) {
          SDL_Delay(110);
          sound.setRainAmbience(.42f);
        }
        SoundMixChecks::rain(sound,80,.42f);
        sound.setSoundVolume(0);
        SoundMixChecks::effect(sound,0);
        for(int i=0;i<7;++i) {
          SDL_Delay(110);
          sound.setRainAmbience(.42f);
        }
        SoundMixChecks::rain(sound,0,.42f);
      } else {
        sound.enableMusic(false);
        sound.enableMusic(true);
        sound.changeTrack(NEXT_TRACK);
        sound.playSound("Click");
        sound.playPlacementSound();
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
              << " with 1,000 volume changes and mix checks\n";
  } catch(const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
