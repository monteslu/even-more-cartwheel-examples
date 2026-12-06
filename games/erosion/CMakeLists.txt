# Erosion: a port of mrdoob's Erosion (MIT, CREDITS) extended into a game: a steel ball rolled against the clock
# round slot canyons his code grows from seeds of our own (src/port.h, src/main.c).
#   erosion        the game
#   erosion_auto   the same, its bot rolling the first course (hosts that send no input, the look checks); it also
#                     carries his own canyon (canyon.bin), for the port's side by sides (the "course" command)
# The canyon assets (kept in assets/) are made by tools/erosion (npm install there; node tools/erosion/build-canyon.mjs for his,
# build-course.mjs <seed> ... for the courses, build-sky.mjs: about five minutes a canyon).
set(EROSION_SRC src/main.c src/asset.c src/world.c src/post.c src/walk.c src/fx.c src/sound.c src/hud.c src/sandnoise.c src/course.c)
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/erosion.txt)
cw_add_app(erosion SOURCES ${EROSION_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots-game.txt)
cw_add_app(erosion_auto SOURCES ${EROSION_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(erosion_auto PRIVATE EROSION_AUTOPILOT=1)
