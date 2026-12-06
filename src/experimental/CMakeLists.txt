# CMakeLists.txt

# Executables -----------------------------------------------------------------------------------------------

# comm ......................................................................................................

gaiaAddLibrary(comm STATIC)
target_sources(comm PRIVATE comm/Message.cc)
target_link_libraries(comm PUBLIC Rocket::rocket)

gaiaAddExecutable(comm-local-client comm/comm-local-client.cc)
target_link_libraries(comm-local-client PRIVATE comm)

gaiaAddExecutable(comm-local-server comm/comm-local-server.cc)
target_link_libraries(comm-local-server PRIVATE comm)

gaiaAddExecutable(comm-tcp-client comm/comm-tcp-client.cc)
target_link_libraries(comm-tcp-client PRIVATE comm)

gaiaAddExecutable(comm-tcp-server comm/comm-tcp-server.cc)
target_link_libraries(comm-tcp-server PRIVATE comm)

# guy .......................................................................................................

if(ROCKET_GUI)
  gaiaAddExecutable(guy guy/main.cc)
  target_link_libraries(guy PRIVATE Rocket::rocket-gui)
  if (GAIA_OS_WINDOWS)
    target_link_options(guy PRIVATE /subsystem:windows)
  endif()

  set(xrc_files ${CMAKE_CURRENT_SOURCE_DIR}/guy/resource.xrc)
  gaiaIsMultiConfig(isMultiConfig)
  if(isMultiConfig)
    set(resource_dir ${CMAKE_CURRENT_BINARY_DIR}/guy/$<CONFIG>)
  else()
    set(resource_dir ${CMAKE_CURRENT_BINARY_DIR}/guy)
  endif()
  set(resource_cc ${resource_dir}/resource.cc)
  set(wxrc $<TARGET_FILE:wxrc>)

  add_custom_command(
    OUTPUT ${resource_cc}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${resource_dir}
    COMMAND ${wxrc} -c -o ${resource_cc} ${xrc_files}
    DEPENDS ${xrc_files}
            ${CMAKE_CURRENT_SOURCE_DIR}/guy/logo.svg
            ${CMAKE_CURRENT_SOURCE_DIR}/guy/back.svg
            ${CMAKE_CURRENT_SOURCE_DIR}/guy/forward.svg
            wxrc
    COMMENT "Compiling XRC resources"
  )

  target_sources(guy PRIVATE ${resource_cc})
endif()

# thrull ....................................................................................................

if(ROCKET_GUI)
  # miniaudio, compiled without the project's warning flags
  find_package(Threads REQUIRED)
  add_library(miniaudio STATIC ${miniaudio_SOURCE_DIR}/miniaudio.c)
  target_include_directories(miniaudio SYSTEM PUBLIC ${miniaudio_SOURCE_DIR})
  # Only the low-level device API is needed
  target_compile_definitions(miniaudio PUBLIC
    MA_NO_DECODING MA_NO_ENCODING MA_NO_ENGINE MA_NO_GENERATION MA_NO_NODE_GRAPH MA_NO_RESOURCE_MANAGER)
  if(NOT GAIA_OS_WINDOWS AND NOT GAIA_OS_MACOS)
    target_link_libraries(miniaudio PUBLIC Threads::Threads m ${CMAKE_DL_LIBS})
  endif()

  gaiaAddExecutable(thrull
    thrull/Audio.cc
    thrull/Game.cc
    thrull/GamePanel.cc
    thrull/Gamepad.cc
    thrull/Level.cc
    thrull/main.cc
    thrull/Music.cc
    thrull/Renderer.cc
    thrull/SoundEffects.cc
  )
  target_link_libraries(thrull PRIVATE miniaudio Rocket::rocket-gui)
  if (GAIA_OS_WINDOWS)
    target_link_options(thrull PRIVATE /subsystem:windows)
  endif()

  set(xrc_files ${CMAKE_CURRENT_SOURCE_DIR}/thrull/resource.xrc)
  gaiaIsMultiConfig(isMultiConfig)
  if(isMultiConfig)
    set(resource_dir ${CMAKE_CURRENT_BINARY_DIR}/thrull/$<CONFIG>)
  else()
    set(resource_dir ${CMAKE_CURRENT_BINARY_DIR}/thrull)
  endif()
  set(resource_cc ${resource_dir}/resource.cc)
  set(wxrc $<TARGET_FILE:wxrc>)

  add_custom_command(
    OUTPUT ${resource_cc}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${resource_dir}
    COMMAND ${wxrc} -c -o ${resource_cc} ${xrc_files}
    DEPENDS ${xrc_files}
            ${CMAKE_CURRENT_SOURCE_DIR}/thrull/logo.svg
            wxrc
    COMMENT "Compiling XRC resources"
  )

  target_sources(thrull PRIVATE ${resource_cc})
endif()

# toy .......................................................................................................

gaiaAddExecutable(toy toy/main.cc)
target_link_libraries(toy PRIVATE Rocket::rocket)

# EOF
