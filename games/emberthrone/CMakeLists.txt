# Ember Throne: a third-person action adventure in one connected world (DESIGN.md).
#   emberthrone        the game
#   emberthrone_auto   a bot plays it through the controls (for hosts that send no input, the gates and the soak)
#   emberthrone_bench  the bot in the busiest fight with the most drawn (the perf gate's scene; carts read no environment)
set(SRC main.c sim.c world.c view.c bot.c fx.c rules.c tale.c ${CMAKE_CURRENT_SOURCE_DIR}/../common/coplanar.c)
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/emberthrone.txt)
cw_add_app(emberthrone SOURCES ${SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
cw_add_app(emberthrone_auto SOURCES ${SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(emberthrone_auto PRIVATE ADV_AUTOPILOT=1)
add_dependencies(emberthrone_auto_pack emberthrone_pack)
cw_add_app(emberthrone_bench SOURCES ${SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(emberthrone_bench PRIVATE ADV_AUTOPILOT=1 ADV_BENCH=1)
add_dependencies(emberthrone_bench_pack emberthrone_pack)
# The carts' memory ceiling: 2 GiB instead of the engine's 1 GiB. On a WebGPU host the cart's heap peaks about 590 MB
# above a GL host's at the same frame while the world's textures upload in the first frames (984 MB against 400 MB at
# 1080p, the engine's own tracked memory 174 MB on both), so the world's materials at 1024 left no headroom under 1 GiB
# and a WebGPU host stopped the cart (unreachable). Hosts reserve what the module declares (wasmcart CartHost: the
# memory import's maximum), so this is the cart's own setting, no host change. Last --max-memory on the link line wins.
if(CW_CART)
  foreach(_app emberthrone emberthrone_auto emberthrone_bench)
    target_link_options(${_app} PRIVATE -Wl,--max-memory=2147483648)
  endforeach()
endif()
