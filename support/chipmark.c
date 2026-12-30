/* The linker flags a hunk as CHIP only if an input section carries the chip attribute (GCC's __chip does),
   NOT for vasm-assembled sections that merely are named .datachip. All our chip images (gadget/cycle/check images,
   button images, ConfigOpus chip data) live in vasm .datachip sections; linking this object in marks the whole
   .datachip hunk as chip RAM. */
__chip unsigned short __chipmark_keep[2] = { 0x4348, 0x4950 };   /* "CHIP" - non-zero so it lands in .datachip */
