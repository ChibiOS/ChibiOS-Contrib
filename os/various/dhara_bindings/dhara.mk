# Dhara and its generic logical-sector binding.
DHARADIR = $(CHIBIOS_CONTRIB)/os/various/dhara-0e083ded62b9
ifeq ($(wildcard $(DHARADIR)/dhara/map.c),)
$(error Extract os/various/dhara-0e083ded62b9.zip into os/various first)
endif

ALLCSRC += $(CHIBIOS_CONTRIB)/os/various/dhara_bindings/dhara_bindings.c \
           $(DHARADIR)/dhara/map.c \
           $(DHARADIR)/dhara/journal.c \
           $(DHARADIR)/dhara/error.c
ALLINC += $(CHIBIOS_CONTRIB)/os/various/dhara_bindings $(DHARADIR)/include
