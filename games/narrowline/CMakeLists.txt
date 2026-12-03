# Narrowline: a steel ball rolled against the clock round slot canyons grown by mrdoob's Erosion (MIT, CREDITS) from
# seeds of our own (src/port.h, src/main.c).
#   narrowline        the game
#   narrowline_auto   the same, its bot rolling the first course (hosts that send no input, the look checks); it also
#                     carries his own canyon (canyon.bin), for the port's side by sides (the "course" command)
# The canyon assets (kept in assets/) are made by tools/erosion (npm install there; node tools/erosion/build-canyon.mjs for his,
# build-course.mjs <seed> ... for the courses, build-sky.mjs: about five minutes a canyon).
set(NARROWLINE_SRC src/main.c src/asset.c src/world.c src/post.c src/walk.c src/fx.c src/sound.c src/hud.c)
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/narrowline.txt)
cw_add_app(narrowline SOURCES ${NARROWLINE_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots-game.txt)
cw_add_app(narrowline_auto SOURCES ${NARROWLINE_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(narrowline_auto PRIVATE NARROWLINE_AUTOPILOT=1)
