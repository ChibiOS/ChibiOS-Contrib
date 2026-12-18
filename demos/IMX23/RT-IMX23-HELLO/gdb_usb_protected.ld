/* The vectors precede this section and must also remain unbreakpointable. */
SECTIONS
{
  __gdb_usb_protected_start__ = ORIGIN(flash);
  .gdb_usb_protected : ALIGN(4)
  {
    *gdb_usb_inspect.o(.text .text.*)
    *gdb_usb_inspect_arm.o(.text .text.*)
    *gdb_arm_exception.o(.text .text.*)
    *gdb_arm.o(.text .text.*)
    *gdb_rsp.o(.text .text.*)
    *gdb_target.o(.text .text.*)
    *gdb_session.o(.text .text.*)
    *hal_usb_lld.o(.text .text.*)
    *libc.a:*(.text .text.*)
    *libg.a:*(.text .text.*)
    *libgcc.a:*(.text .text.*)
    __gdb_usb_protected_end__ = ABSOLUTE(.);
  } > flash
  ASSERT(ADDR(startup) == ORIGIN(flash), "GDB layout moved the vectors")
  ASSERT(gdb_arm_undefined_entry >= __gdb_usb_protected_start__ &&
         gdb_arm_undefined_entry < __gdb_usb_protected_end__,
         "GDB exception entry is not protected")
  ASSERT(gdb_arm_undefined_handler >= __gdb_usb_protected_start__ &&
         gdb_arm_undefined_handler < __gdb_usb_protected_end__,
         "GDB exception handler is not protected")
  ASSERT(imx23_usb_poll_transfer >= __gdb_usb_protected_start__ &&
         imx23_usb_poll_transfer < __gdb_usb_protected_end__,
         "GDB USB polling is not protected")
  ASSERT(memcpy >= __gdb_usb_protected_start__ &&
         memcpy < __gdb_usb_protected_end__, "memcpy is not protected")
  ASSERT(memcmp >= __gdb_usb_protected_start__ &&
         memcmp < __gdb_usb_protected_end__, "memcmp is not protected")
  ASSERT(memset >= __gdb_usb_protected_start__ &&
         memset < __gdb_usb_protected_end__, "memset is not protected")
  ASSERT(strlen >= __gdb_usb_protected_start__ &&
         strlen < __gdb_usb_protected_end__, "strlen is not protected")
}
INSERT BEFORE .text;
