find_package(Qt6 REQUIRED COMPONENTS Core Test)

set(CMAKE_AUTOMOC ON)

# The unit under test is pure QtCore, so it is compiled directly rather than
# linked against the flameshot executable target.
add_executable(tst_monitorfocus
  tst_monitorfocus.cpp
  ${CMAKE_SOURCE_DIR}/src/utils/monitorfocus.cpp
)

target_include_directories(tst_monitorfocus PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_monitorfocus PRIVATE Qt6::Core Qt6::Test)

add_test(NAME monitorfocus COMMAND tst_monitorfocus)

add_executable(tst_dprscaling
  tst_dprscaling.cpp
  ${CMAKE_SOURCE_DIR}/src/utils/dprscaling.cpp
)

target_include_directories(tst_dprscaling PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_dprscaling PRIVATE Qt6::Core Qt6::Test)

add_test(NAME dprscaling COMMAND tst_dprscaling)

add_executable(tst_resizehandles
  tst_resizehandles.cpp
  ${CMAKE_SOURCE_DIR}/src/utils/resizehandles.cpp
)

target_include_directories(tst_resizehandles PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_resizehandles PRIVATE Qt6::Core Qt6::Test)

add_test(NAME resizehandles COMMAND tst_resizehandles)

# Screenshot+: hotkey conflict logic (pure shortcut comparison).
find_package(Qt6 REQUIRED COMPONENTS Gui)
add_executable(tst_hotkeyconflictguard
  tst_hotkeyconflictguard.cpp
  ${CMAKE_SOURCE_DIR}/src/core/hotkeyconflictguard.cpp
)
target_include_directories(tst_hotkeyconflictguard PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_hotkeyconflictguard PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
add_test(NAME hotkeyconflictguard COMMAND tst_hotkeyconflictguard)

# Screenshot+: portable config path logic (pure QtCore).
add_executable(tst_portableconfig
  tst_portableconfig.cpp
  ${CMAKE_SOURCE_DIR}/src/utils/portableconfig.cpp
)
target_include_directories(tst_portableconfig PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_portableconfig PRIVATE Qt6::Core Qt6::Test)
add_test(NAME portableconfig COMMAND tst_portableconfig)

# Screenshot+: drag routing (new number bubble vs moving the selected one).
add_executable(tst_dragrouting
  tst_dragrouting.cpp
)
target_include_directories(tst_dragrouting PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_dragrouting PRIVATE Qt6::Core Qt6::Test)
add_test(NAME dragrouting COMMAND tst_dragrouting)

# Screenshot+: keeping annotations inside the capture selection.
add_executable(tst_selectionclamp
  tst_selectionclamp.cpp
)
target_include_directories(tst_selectionclamp PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_selectionclamp PRIVATE Qt6::Core Qt6::Test)
add_test(NAME selectionclamp COMMAND tst_selectionclamp)

# Screenshot+: pending object-edit / undo-push decisions.
add_executable(tst_undopending
  tst_undopending.cpp
)
target_include_directories(tst_undopending PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_undopending PRIVATE Qt6::Core Qt6::Test)
add_test(NAME undopending COMMAND tst_undopending)

# Screenshot+: Copy+Save handshake arm expiry (pure).
add_executable(tst_copysavehandshake
  tst_copysavehandshake.cpp
)
target_include_directories(tst_copysavehandshake PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_copysavehandshake PRIVATE Qt6::Core Qt6::Test)
add_test(NAME copysavehandshake COMMAND tst_copysavehandshake)

# Screenshot+: shared text wrapping (editor == committed object).
add_executable(tst_textwrap
  tst_textwrap.cpp
)
target_include_directories(tst_textwrap PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_textwrap PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
add_test(NAME textwrap COMMAND tst_textwrap)

# Screenshot+: config export secret stripping (pure).
add_executable(tst_configexport
  tst_configexport.cpp
)
target_include_directories(tst_configexport PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_configexport PRIVATE Qt6::Core Qt6::Test)
add_test(NAME configexport COMMAND tst_configexport)
