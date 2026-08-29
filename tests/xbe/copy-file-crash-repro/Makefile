XBE_TITLE = copy-file-crash-repro
GEN_XISO = $(CURDIR)/copy-file-crash-repro.iso
NXDK_DIR ?= $(CURDIR)/../../../third_party/nxdk
SRCS = $(CURDIR)/main.c $(CURDIR)/file_util.c

include $(NXDK_DIR)/Makefile

$(OUTPUT_DIR)/dma_surface_tests/opaque_white.raw: $(CURDIR)/dma_surface_tests/opaque_white.raw | $(OUTPUT_DIR)/dma_surface_tests
	cp $< $@

$(OUTPUT_DIR)/dma_surface_tests: $(OUTPUT_DIR)
	mkdir -p $@

$(GEN_XISO): $(OUTPUT_DIR)/dma_surface_tests/opaque_white.raw
