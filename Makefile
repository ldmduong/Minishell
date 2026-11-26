BUILD_DIR := build

.PHONY: all run test clean rebuild memcheck

all:
	cmake -S . -B $(BUILD_DIR)
	cmake --build $(BUILD_DIR) -j

run: all
	./$(BUILD_DIR)/minishell

test:
	cmake -S . -B "$(BUILD_DIR)" -DBUILD_TESTING=ON
	cmake --build "$(BUILD_DIR)" -j2
	cd "$(BUILD_DIR)" && ctest --output-on-failure

clean:
	rm -rf $(BUILD_DIR) install
	
clean-files:
	find $(BUILD_DIR) install -type f -delete 2>/dev/null || true

rebuild: clean
	$(MAKE) all

memcheck:
	cmake -S . -B "$(BUILD_DIR)" -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Debug
	cmake --build "$(BUILD_DIR)" -j2
	"$(BUILD_DIR)/memcheck" "$(BUILD_DIR)"
