##############################################################################
# Multi-project makefile rules
#

TARGETS = sn32f240 sn32f240b sn32f240c sn32f260 sn32f290

all: $(TARGETS)

clean: $(addprefix clean-,$(TARGETS))

$(TARGETS):
	+@$(MAKE) --no-print-directory -f ./make/$@.make all

$(addprefix clean-,$(TARGETS)): clean-%:
	+@$(MAKE) --no-print-directory -f ./make/$*.make clean

.PHONY: all clean $(TARGETS) $(addprefix clean-,$(TARGETS))

#
##############################################################################
