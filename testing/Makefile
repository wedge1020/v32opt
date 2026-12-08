# Find all subdirectories containing a Makefile
# This dynamically filters out folders that do not need to be compiled
SUBDIRS := $(dir $(wildcard */Makefile))

# The sub-makes assemble and pack with the stock Vircon32 DevTools. Without them (not in PATH) every
# one of them would fail at its first "assemble"; say so once and skip, instead of ending in an error.
HAVE_DEVTOOLS := $(shell command -v assemble >/dev/null 2>&1 && command -v packrom >/dev/null 2>&1 && echo yes)

# primes is compiled by v32lua (another project); without it that one is left out, not failed.
ifeq ($(shell command -v v32lua >/dev/null 2>&1 && echo yes),yes)
RUNDIRS := $(SUBDIRS)
else
RUNDIRS := $(filter-out primes/,$(SUBDIRS))
endif

.PHONY: all debug clean

# --- Default Target ---
# Runs a standard 'make' in each subdirectory
all:
ifneq ($(HAVE_DEVTOOLS),yes)
	@echo "testing: skipped (assemble and packrom of the stock Vircon32 DevTools are not in PATH)"
else
	@for dir in $(RUNDIRS); do \
		echo "========================================"; \
		echo "Entering directory: $$dir"; \
		echo "========================================"; \
		$(MAKE) -C $$dir || exit 1; \
	done
	@case " $(RUNDIRS) " in *" primes/ "*) ;; *) echo "testing: skipped primes (v32lua is not in PATH)" ;; esac
endif

# --- Debug Target ---
# Runs 'make debug' in each subdirectory
debug:
ifneq ($(HAVE_DEVTOOLS),yes)
	@echo "testing: skipped (assemble and packrom of the stock Vircon32 DevTools are not in PATH)"
else
	@for dir in $(RUNDIRS); do \
		echo "========================================"; \
		echo "Entering directory (DEBUG): $$dir"; \
		echo "========================================"; \
		$(MAKE) -C $$dir debug || exit 1; \
	done
endif

# --- Clean Target ---
# Runs 'make clean' in each subdirectory
clean:
	@for dir in $(SUBDIRS); do \
		echo "========================================"; \
		echo "Cleaning directory: $$dir"; \
		echo "========================================"; \
		$(MAKE) -C $$dir clean; \
	done
