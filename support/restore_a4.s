	; __restore_a4 for a baserel library built with -nostartfiles:
	; the linker defines ___a4_init as the base-relative data pointer.
	section "text",code
	xdef ___restore_a4
	xref ___a4_init
___restore_a4:
	lea ___a4_init,a4
	rts
