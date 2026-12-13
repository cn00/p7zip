QMAKE ?= qmake
BUILD_DIR ?= build

.PHONY: all clean test

all: $(BUILD_DIR)/Makefile
	$(MAKE) -C $(BUILD_DIR)

$(BUILD_DIR)/Makefile: p7zip-gui.pro
	mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && $(QMAKE) $(abspath p7zip-gui.pro)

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