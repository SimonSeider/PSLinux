set(PSLINUX_COMMANDS
	cat cd clear cp date dmesg echo eject export free halt help
	hostname ls mkdir mount nano ps pwd reboot rm rmdir source sync
	touch uname uptime which whoami
)

set(_iso_entries "")
set(_targets "")
foreach(cmd ${PSLINUX_COMMANDS})
	psn00bsdk_add_executable(cmd_${cmd} GPREL ${cmd}.c)
	target_include_directories(cmd_${cmd} PRIVATE ${PROJECT_SOURCE_DIR}/sdk/include)
	target_link_options(cmd_${cmd} PRIVATE -Ttext=0x80100000)

	string(TOUPPER ${cmd} _upper)
	string(APPEND _iso_entries
		"\t\t\t\t<file name=\"${_upper}.EXE\" type=\"data\" source=\"commands/cmd_${cmd}.exe\"/>\n")
	list(APPEND _targets cmd_${cmd})
endforeach()

set(ISO_BIN_ENTRIES "${_iso_entries}" PARENT_SCOPE)
set(COMMAND_TARGETS "${_targets}" PARENT_SCOPE)
