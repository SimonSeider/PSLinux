# shim.s the trampoline into an execd ps exe and hopefully back
#
# long exec_call(uint32_t pc, uint32_t gp, uint32_t sp,
#                int argc, const char **argv)
#
# hops onto the programs stack jumps to its entry point with argc and
# argv in a0 and a1 which psn00bsdks _start forwards to main then puts
# the kernels registers back when the program returns callee saved
# regs survive because the programs compiled code honors the o32 abi
# gp does not so it gets saved by hand

.set noreorder

.section .text.exec_call, "ax", @progbits
.global exec_call
.type exec_call, @function

exec_call:
	addiu $sp, -48
	sw    $ra, 0($sp)
	sw    $s0, 4($sp)
	sw    $s1, 8($sp)
	sw    $s2, 12($sp)
	sw    $s3, 16($sp)
	sw    $s4, 20($sp)
	sw    $s5, 24($sp)
	sw    $s6, 28($sp)
	sw    $s7, 32($sp)
	sw    $fp, 36($sp)
	sw    $gp, 40($sp)

	lw    $t0, 64($sp)      # argv the 5th arg from the caller stack slot
	move  $s0, $sp          # hang onto the kernel sp
	move  $s1, $a0          # entry pc
	move  $gp, $a1          # program gp its crt0 resets it anyway
	move  $sp, $a2          # program stack
	move  $a0, $a3          # argc
	jalr  $s1
	move  $a1, $t0          # argv riding the delay slot

	move  $sp, $s0          # back on the kernel stack
	lw    $ra, 0($sp)
	lw    $s0, 4($sp)
	lw    $s1, 8($sp)
	lw    $s2, 12($sp)
	lw    $s3, 16($sp)
	lw    $s4, 20($sp)
	lw    $s5, 24($sp)
	lw    $s6, 28($sp)
	lw    $s7, 32($sp)
	lw    $fp, 36($sp)
	lw    $gp, 40($sp)
	jr    $ra
	addiu $sp, 48
