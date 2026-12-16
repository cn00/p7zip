QMAKE ?= qmake
BUILD_DIR ?= build
ENGINE_DIR := $(abspath $(BUILD_DIR))/7zz-engine
ifeq ($(shell uname -s),Darwin)
ENGINE_DEST := $(BUILD_DIR)/p7zip-gui.app/Contents/MacOS/7zz
else
ENGINE_DEST := $(BUILD_DIR)/7zz
endif

.PHONY: all clean test 7zz

all: $(BUILD_DIR)/Makefile
	$(MAKE) -C $(BUILD_DIR)

$(BUILD_DIR)/Makefile: p7zip-gui.pro Info.plist
	mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && $(QMAKE) $(abspath p7zip-gui.pro)
ifeq ($(shell uname -s),Darwin)
	$(MAKE) -C $(BUILD_DIR) -B p7zip-gui.app/Contents/Info.plist
endif

7zz: all
	$(MAKE) -C ../CPP/7zip/Bundles/Alone2 -f makefile.gcc O=$(ENGINE_DIR)
	cp $(ENGINE_DIR)/7zz $(ENGINE_DEST)

test:
	mkdir -p $(BUILD_DIR)/tests/list $(BUILD_DIR)/tests/gui
	cd $(BUILD_DIR)/tests/list && $(QMAKE) $(abspath tests/tests.pro)
	$(MAKE) -C $(BUILD_DIR)/tests/list
	$(BUILD_DIR)/tests/list/tests
	cd $(BUILD_DIR)/tests/gui && $(QMAKE) $(abspath tests/gui-tests.pro)
	$(MAKE) -C $(BUILD_DIR)/tests/gui
	QT_QPA_PLATFORM=offscreen $(BUILD_DIR)/tests/gui/gui-tests

clean:
	@for dir in $(BUILD_DIR) $(BUILD_DIR)/tests/list $(BUILD_DIR)/tests/gui; do \
		if test -f "$$dir/Makefile"; then $(MAKE) -C "$$dir" clean || exit $$?; fi; \
	done