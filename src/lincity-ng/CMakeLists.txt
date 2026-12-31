add_executable(lincity-ng
  ButtonPanel.cpp
  ButtonPanel.hpp
  Config.cpp
  Config.hpp
  CrashLog.cpp
  CrashLog.hpp
  StartupLog.hpp
  Dialog.cpp
  Dialog.hpp
  EconomyGraph.cpp
  EconomyGraph.hpp
  Game.cpp
  GameCouncil.cpp
  GameUiChecks.cpp
  Game.hpp
  GameView.cpp
  GameViewEffects.cpp
  GameView.hpp
  CityNews.hpp
  MarineVisual.hpp
  CityOverview.hpp
  WaterVisual.hpp
  WaterfallVisual.hpp
  TerrainProjection.hpp
  RailVisual.hpp
  NewYear.hpp
  HelpWindow.cpp
  HelpWindow.hpp
  main.cpp
  main.hpp
  MainLincity.cpp
  MainLincity.hpp
  MainMenu.cpp
  MainMenu.hpp
  MapPoint.hpp
  MiniMap.cpp
  MiniMap.hpp
  Mps.cpp
  Mps.hpp
  PBar.cpp
  PBar.hpp
  ScreenInterface.cpp
  Sound.cpp
  Sound.hpp
  AudioMix.hpp
  TimerInterface.cpp
  TimerInterface.hpp
  UserOperation.cpp
  UserOperation.hpp
  Util.cpp
  Util.hpp
)

set_target_properties(lincity-ng PROPERTIES OUTPUT_NAME city-evolution)
if(WIN32)
  enable_language(RC)
  set_target_properties(lincity-ng PROPERTIES OUTPUT_NAME CityEvolution)
  target_sources(lincity-ng PRIVATE "${CMAKE_SOURCE_DIR}/contrib/windows/game.rc")
  target_include_directories(lincity-ng PRIVATE "${CMAKE_SOURCE_DIR}/data")
endif()

target_link_libraries(lincity-ng
  PUBLIC
  LinCity::lib
  LinCity::gui
  $<IF:$<TARGET_EXISTS:SDL3::SDL3>,SDL3::SDL3,SDL3::SDL3-static>
  $<IF:$<TARGET_EXISTS:SDL3_mixer::SDL3_mixer>,SDL3_mixer::SDL3_mixer,SDL3_mixer::SDL3_mixer-static>
  PRIVATE
  cfgpath
  gettextutil
  $<TARGET_NAME_IF_EXISTS:SDL3::SDL3main>
  $<IF:$<TARGET_EXISTS:SDL3_image::SDL3_image>,SDL3_image::SDL3_image,SDL3_image::SDL3_image-static>
  fmt::fmt
  xmlutil
  ptrutil
)

include_directories(.)

include(TranslateTarget)
translate_target(lincity-ng lincity-ng.pot)

if(LINCITYNG_EVOLUTION_CHECKS)
  target_compile_definitions(lincity-ng PRIVATE CE_UI_SCREENSHOTS)
endif()
