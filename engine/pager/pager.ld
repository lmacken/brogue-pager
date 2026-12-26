/* The engine's variables, all of them in two pieces: a snapshot of a game is
   a copy of these (pager_save.c). For gcc -r; the linker makes __start_ and
   __stop_ symbols for them later. */
SECTIONS
{
	engine_data 0 : { *(.data .data.* .sdata .sdata.*) }
	engine_bss 0 : { *(.bss .bss.* .sbss .sbss.* COMMON) }
}
