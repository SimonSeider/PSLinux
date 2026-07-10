cmake_minimum_required(VERSION 3.21)

project(
	PSLinux
	LANGUAGES    C ASM
	VERSION      1.0.0
	DESCRIPTION  "Linux-like OS for the PS1 with a disc-swap program loader"
)


psn00bsdk_add_executable(pslinux NOGPREL
	src/main.c
	src/gfx.c
	src/kernel.c
	src/vfs.c
	src/vkbd.c
	src/exec.c
	src/shell.c
	src/shim.s
)
target_include_directories(pslinux PRIVATE sdk/include)

add_custom_command(
	TARGET pslinux POST_BUILD
	COMMAND
		${CMAKE_COMMAND}
		-DMAP=${CMAKE_CURRENT_BINARY_DIR}/pslinux.map
		-P ${PROJECT_SOURCE_DIR}/tools/check_size.cmake
)

# link cmd exes
add_subdirectory(src/commands commands)

psn00bsdk_add_cd_image(
	pslinux_iso pslinux iso.xml
	DEPENDS pslinux ${COMMAND_TARGETS}
)
