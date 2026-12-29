cmake_minimum_required(VERSION 3.2)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
	set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
	message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()
add_compile_options(-g -Wall -Wextra -Wno-unused-parameter -Wno-pointer-sign -Wno-sign-compare -Wno-switch)


project(vitamoon)

include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
# Package identity and version: the place to edit them (docs/RELEASING.md).
# The name and data folder used by the code are in src/app_info.h.
# VMOON0001 is the app's own title ID: it installs next to Moonlight
# (XYZZ00002) and keeps its data in ux0:data/vitamoon. Up to 1.0.0-beta.1 the
# app was Lune (LUNE00001, ux0:data/lune): its folder is moved on first start.
set(TITLE_ID "VMOON0001")
set(TITLE "VitaMoon")
set(LIVEAREA_TITLE "VITAMOON")
set(LIVEAREA_SUBTITLE "GAME STREAMING\nFROM YOUR PC")
set(VERSION_MAJOR "2")
set(VERSION_MINOR "1")
set(VERSION_PATCH "0")
set(VERSION_LABEL "beta.1")     # empty for a final release, e.g. "beta.1" or "rc.1" before one
set(VERSION_NAME "Pleine Lune")  # milestone name, shown in the docs
if(VERSION_LABEL)
	set(VERSION_TEXT "v${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}-${VERSION_LABEL}")
else()
	set(VERSION_TEXT "v${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_PATCH}")
endif()

execute_process(COMMAND
	python -c "print('%02d.%02d' % (${VERSION_MAJOR}, ${VERSION_MINOR}))"
	OUTPUT_VARIABLE APP_VER
)
string(REPLACE "\n" "" APP_VER "${APP_VER}")

add_definitions(-DAPP_TITLE_ID=\"${TITLE_ID}\")
add_definitions(-DVERSION_MAJOR=${VERSION_MAJOR})
add_definitions(-DVERSION_MINOR=${VERSION_MINOR})
add_definitions(-DVERSION_PATCH=${VERSION_PATCH})
add_definitions(-DVERSION_TEXT=\"${VERSION_TEXT}\")

# Build identifier (branch + short commit) shown in the main menu, so a tester
# can always tell which build is installed on the Vita.
execute_process(COMMAND git rev-parse --short=7 HEAD
	WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
	OUTPUT_VARIABLE BUILD_COMMIT
	OUTPUT_STRIP_TRAILING_WHITESPACE
	ERROR_QUIET
)
if(DEFINED ENV{BUILD_BRANCH})
	set(BUILD_BRANCH "$ENV{BUILD_BRANCH}")
else()
	execute_process(COMMAND git rev-parse --abbrev-ref HEAD
		WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
		OUTPUT_VARIABLE BUILD_BRANCH
		OUTPUT_STRIP_TRAILING_WHITESPACE
		ERROR_QUIET
	)
endif()
if(BUILD_COMMIT)
	add_definitions(-DBUILD_ID=\"${BUILD_BRANCH}-${BUILD_COMMIT}\")
endif()

# gnu99 rather than c99: the code relies on POSIX/GNU declarations such as strdup.
# -fpermissive keeps GCC >= 14 from turning legacy warnings (implicit declarations,
# int/pointer conversions) into hard errors in this code base and its submodules.
#
# This line replaces CMAKE_C_FLAGS outright and no build type is selected, so the
# optimisation level has to be given here: the original build compiled the app,
# moonlight-common-c (FEC included), ENet and the rest at -O0. VITA_OPT_LEVEL can
# be set to -O0 for a debugging build. Debug info (-g) stays, for crash dumps.
set(VITA_OPT_LEVEL "-O2" CACHE STRING "Optimisation flag for all C sources (-O0 to debug)")
set(CMAKE_C_FLAGS "-Wl,-q -g ${VITA_OPT_LEVEL} -std=gnu99 -fpermissive -D__vita__")

# vita-elf-create writes about 4 KB of module data after the code segment; when
# the code ended less than that before the next 64 KB boundary (where the data
# segment starts) it failed ("Cannot allocate 4000 bytes for SCE data at end of
# segment 0; segment 1 overlaps", first seen while building 1.7.0-beta.1). The
# SDK's linker script keeps __sce_headroom bytes free there when it is defined.
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--defsym,__sce_headroom=0x2000")
# The SDK's crtn.o does not say whether it needs an executable stack; the Vita ignores the answer.
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--no-warn-execstack")
# The letters of a text are drawn together (src/gui/text_batch.c).
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--wrap=vita2d_draw_texture_tint_part_scale")



include_directories(
	include/
	src/
	third_party/moonlight-common-c/src/
	libgamestream/
	third_party/libuuid/src/
	third_party/h264bitstream/
	third_party/enet/include/
	third_party/inih/
	third_party/mdnsniff/
	third_party/qrcodegen/
	third_party/libvita2d/
)


add_executable(${PROJECT_NAME}.elf
	src/config.c
	src/input/mapping.c
	src/connection.c
	src/safe_file.c
	src/sessions.c
	src/conn_test.c
	src/update.c
	src/assets.c
	src/vpk.c
	src/debug.c
	src/log.c
	src/log_core.c
	src/main.c
	src/platform.c
	src/device.c
	src/route.c
	src/wifi_rate.c
	src/option_test.c
	src/net_address.c
	src/check_dir.c
	src/wake_on_lan.c
	src/audio/vita.c
	src/video/vita.c
	src/video/stream_stats.c
	src/video/latency_test.c
	src/video/press_meter.c
	src/video/frame_trace.c
	src/video/thread_stats.c
	src/gui/boxart.c
	src/gui/cover_shape.c
	src/gui/kit.c
	src/gui/say.c
	src/gui/sound.c
	src/gui/report_screen.c
	src/gui/update_screen.c
	src/report.c
	third_party/qrcodegen/qrcodegen.c
	src/gui/shell.c
	src/gui/games.c
	src/gui/sec_games.c
	src/gui/pcs.c
	src/gui/sec_sessions.c
	src/gui/settings.c
	src/gui/sec_help.c
	src/gui/play.c
	src/gui/add_pc.c
	src/gui/quickmenu.c
	src/gui/netwarn.c
	src/gui/gamesay.c
	src/gui/text_batch.c
	src/gui/buttons_sheet.c
	src/input/vita.c
	src/input/shortcuts.c
	src/power/vita.c
	src/thread_policy.c
	src/input/motion.c
	src/graphics.c
	src/font.c
	src/gui/guilib.c
	src/gui/theme.c
	src/i18n.c
	src/gui/ime.c
	src/gui/splash.c

	libgamestream/client.c
	libgamestream/http.c
	libgamestream/identity.c
	libgamestream/mkcert.c
	libgamestream/sps.c
	libgamestream/url.c
	libgamestream/xml.c

	# moonlight-common-c, ENet, h264bitstream, inih and libuuid are built once,
	# as the static libraries of third_party/CMakeLists.txt linked below (they
	# used to be compiled a second time here, and these copies won).

	src/keyboardsystem.c
	src/input/keyboardkeys.c
	src/input/touchabsolute.c
	src/check_host.c

	# The SDK's libvita2d, but for this file: ours takes its place at the link
	# (third_party/patches/README.md).
	third_party/libvita2d/vita2d.c
)


# Por defecto, solo enlazamos curl y el resto de libs estándar:
target_link_libraries(${PROJECT_NAME}.elf
	-lexpat
	-lcurl
	-lzstd
	moonlight-common-c
	enet
	h264bitstream
	inih
	libuuid
	mdnsniff
	-lz
	-lssl
	-lcrypto
	-lopus
	-lbz2
	-lpthread
	-lSceDisplay_stub
	-lSceCtrl_stub
	-lSceTouch_stub
	-lSceNet_stub
	-lSceNetCtl_stub
	-lScePower_stub
	-lSceRegistryMgr_stub
	-lSceVideodec_stub_weak
	-lSceCodecEngine_stub_weak
	-lSceCommonDialog_stub
	-lSceShellSvc_stub
	-lSceAppMgr_stub
	-lSceAudio_stub
	-lSceIme_stub
	-lSceAppUtil_stub
	-lSceMotion_stub
	-lvita2d
	-lSceGxm_stub
	-lScePgf_stub
	-lSceCommonDialog_stub
	-lfreetype
	-lpng
	-ljpeg
	-lz
	-lm
	-lc
)

add_custom_target(${PROJECT_NAME}.velf ALL
	COMMAND vita-elf-create ${PROJECT_NAME}.elf ${PROJECT_NAME}.velf
)

add_custom_target(param.sfo ALL   
	COMMAND vita-mksfoex -s TITLE_ID=${TITLE_ID} -s APP_VER=${APP_VER} "${TITLE}" param.sfo
)

# LiveArea text with the title, written into the build folder (the source tree
# is not modified by a build). No version in it: the Vita keeps its own copy of
# this page, which an update made from the app itself (src/update.c) does not
# change. The version is in Help, About.
configure_file(${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/template.xml.in
               ${CMAKE_BINARY_DIR}/livearea/template.xml @ONLY)

add_custom_target(${PROJECT_NAME}.vpk ALL
	COMMAND vita-make-fself -a 0x2800000000000001 -at 0x0E -c ${PROJECT_NAME}.velf eboot.bin
	COMMAND vita-pack-vpk -s param.sfo -b eboot.bin
			--add ${CMAKE_SOURCE_DIR}/sce_sys/icon0.png=sce_sys/icon0.png
			--add ${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/bg.png=sce_sys/livearea/contents/bg.png
			--add ${CMAKE_SOURCE_DIR}/sce_sys/livearea/contents/startup.png=sce_sys/livearea/contents/startup.png
			--add ${CMAKE_BINARY_DIR}/livearea/template.xml=sce_sys/livearea/contents/template.xml
			--add ${CMAKE_SOURCE_DIR}/assets/icons.ttf=assets/icons.ttf
			--add ${CMAKE_SOURCE_DIR}/assets/Inter-Regular.otf=assets/Inter-Regular.otf
			--add ${CMAKE_SOURCE_DIR}/assets/Inter-Light.otf=assets/Inter-Light.otf
			--add ${CMAKE_SOURCE_DIR}/assets/Poppins-Regular.ttf=assets/Poppins-Regular.ttf
			--add ${CMAKE_SOURCE_DIR}/assets/LICENSE.Inter=assets/LICENSE.Inter
			--add ${CMAKE_SOURCE_DIR}/assets/LICENSE.Poppins=assets/LICENSE.Poppins
			--add ${CMAKE_SOURCE_DIR}/assets/LICENSE.icons=assets/LICENSE.icons
			--add ${CMAKE_SOURCE_DIR}/assets/bg_night.png=assets/bg_night.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_dawn.png=assets/bg_dawn.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_aurora.png=assets/bg_aurora.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_twilight.png=assets/bg_twilight.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_eclipse.png=assets/bg_eclipse.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_night_sky.png=assets/bg_night_sky.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_dawn_sky.png=assets/bg_dawn_sky.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_aurora_sky.png=assets/bg_aurora_sky.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_twilight_sky.png=assets/bg_twilight_sky.png
			--add ${CMAKE_SOURCE_DIR}/assets/bg_eclipse_sky.png=assets/bg_eclipse_sky.png
			--add ${CMAKE_SOURCE_DIR}/assets/roots.pem=assets/roots.pem
			--add ${CMAKE_SOURCE_DIR}/assets/logo_mark.png=assets/logo_mark.png
			--add ${CMAKE_SOURCE_DIR}/assets/moon.png=assets/moon.png
			${PROJECT_NAME}.vpk
)

add_dependencies(${PROJECT_NAME}.velf ${PROJECT_NAME}.elf)
add_dependencies(${PROJECT_NAME}.vpk ${PROJECT_NAME}.velf param.sfo)

add_subdirectory(third_party)

option(USE_DIR_UMA0 "Keep the data folder in uma0:data/vitamoon instead of ux0:data/vitamoon" OFF)
if(USE_DIR_UMA0)
  add_definitions(-DUSE_DIR_UMA0)
endif()


