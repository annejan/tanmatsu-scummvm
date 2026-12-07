# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Read together with the Makefile that ScummVM's configure writes, from
# CMakeLists.txt: make -f Makefile -f print.mk print-objs
# Prints what upstream's own build would compile, so that the source list
# always follows the engines that configure switched on.

print-objs:
	@echo $(DETECT_OBJS) $(foreach m,$(MODULES),$(MODULE_OBJS-$(m)))

print-defines:
	@echo $(DEFINES)
