# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Read together with the Makefile that ScummVM's configure writes, from
# CMakeLists.txt: make -f Makefile -f print.mk print-objs
# Prints what upstream's own build would compile, so that the source list
# always follows the engines that configure switched on.
#
# print-objs: the objects of the main program. An engine that is a plugin
# (ENABLE_<engine> = DYNAMIC_PLUGIN in config.mk) is not in it, but its
# detection is.
# print-plugins: one line per plugin, "<name> <objects>".

print-objs:
	@echo $(DETECT_OBJS) $(foreach m,$(MODULES),$(if $(PLUGIN-$(m)),,$(MODULE_OBJS-$(m))))

print-plugins:
	@true $(foreach m,$(MODULES),$(if $(PLUGIN-$(m)),$(info $(notdir $(m)) $(MODULE_OBJS-$(m)))))

print-defines:
	@echo $(DEFINES)
