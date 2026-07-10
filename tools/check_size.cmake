# post-build guard for the kernels memory budget
#
# The kernel  must leave room
# for its heap below program memory at 0x80100000. Fail the build if
# _end crosses 0x800E0000
#
# Invoked with: cmake -DMAP=<pslinux.map> -P check_size.cmake

file(READ "${MAP}" _map)
string(REGEX MATCH "\n_end [A-Za-z] ([0-9a-fA-F]+)" _m "${_map}")
if(NOT _m)
	message(FATAL_ERROR "check_size: _end not found in ${MAP}")
endif()

math(EXPR _end   "0x${CMAKE_MATCH_1}" OUTPUT_FORMAT DECIMAL)
math(EXPR _limit "0x800E0000"         OUTPUT_FORMAT DECIMAL)
math(EXPR _prog  "0x80100000"         OUTPUT_FORMAT DECIMAL)
math(EXPR _kern  "(${_end} - 0x80010000) / 1024")
math(EXPR _heap  "(${_prog} - ${_end}) / 1024")

message(STATUS "kernel _end = 0x${CMAKE_MATCH_1} "
	       "(${_kern}K kernel, ${_heap}K heap)")
if(_end GREATER _limit)
	message(FATAL_ERROR
		"check_size: kernel _end 0x${CMAKE_MATCH_1} exceeds "
		"0x800E0000; less than 128K heap left below program "
		"memory. Shrink the ramfs arena")
endif()
