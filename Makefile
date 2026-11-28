CC ?= cc
AR ?= ar
CFLAGS ?= -O2 -g
WARN = -std=c11 -Wall -Wextra -Werror
CPPFLAGS += -Iinclude
BUILD ?= build
SSH_CFLAGS = $(shell pkg-config --cflags libssh2)
SSH_LIBS = $(shell pkg-config --libs libssh2)

.PHONY: all policy sensor test clean
all: $(BUILD)/gpu-telemetry policy
policy: $(BUILD)/libthermal-policy.a $(BUILD)/policy-demo
sensor: $(BUILD)/sensor_gpu.so
$(BUILD):
	mkdir -p $@
$(BUILD)/policy.o: src/policy.c include/policy.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -c $< -o $@
$(BUILD)/libthermal-policy.a: $(BUILD)/policy.o
	$(AR) rcs $@ $<
$(BUILD)/policy-demo: src/policy_demo.c $(BUILD)/libthermal-policy.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@
$(BUILD)/gpu-telemetry: src/gpu_telemetry.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(SSH_CFLAGS) $< -o $@ $(SSH_LIBS) -ldl
$(BUILD)/test-policy: tests/test_policy.c $(BUILD)/libthermal-policy.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $^ -o $@
$(BUILD)/libnvidia-ml.so.1: tests/mock_nvml.c | $(BUILD)
	$(CC) $(CFLAGS) $(WARN) -fPIC -shared $< -o $@
$(BUILD)/test-credential: tests/test_credential.c src/gpu_telemetry.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) $(SSH_CFLAGS) $< -o $@ $(SSH_LIBS) -ldl
$(BUILD)/sensor_gpu.so: src/sensor_gpu.c src/heartbeat.c src/file_metadata.c include/heartbeat.h include/file_metadata.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) -fPIC -fvisibility=hidden -shared -Wl,--no-undefined src/sensor_gpu.c src/heartbeat.c src/file_metadata.c -o $@
$(BUILD)/test-heartbeat: tests/test_heartbeat.c src/heartbeat.c include/heartbeat.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) tests/test_heartbeat.c src/heartbeat.c -o $@
$(BUILD)/test-sensor-exports: tests/test_sensor_exports.c | $(BUILD)
	$(CC) $(CFLAGS) $(WARN) $< -o $@ -ldl
$(BUILD)/test-file-metadata: tests/test_file_metadata.c src/file_metadata.c include/file_metadata.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARN) tests/test_file_metadata.c src/file_metadata.c -o $@
test: all sensor $(BUILD)/test-file-metadata $(BUILD)/test-heartbeat $(BUILD)/test-sensor-exports $(BUILD)/test-policy $(BUILD)/libnvidia-ml.so.1 $(BUILD)/test-credential
	$(BUILD)/test-credential
	$(BUILD)/test-heartbeat
	$(BUILD)/test-file-metadata
	$(BUILD)/test-sensor-exports $(BUILD)/sensor_gpu.so
	$(BUILD)/test-policy
	LD_LIBRARY_PATH="$(abspath $(BUILD))" $(BUILD)/gpu-telemetry --count 2 --interval 1 > $(BUILD)/sample.log
	awk 'NF != 10 || $$1 != "IMGT1" || $$5 !~ /^[0-9]+$$/ || $$6 != 42 || $$7 != 125000 {exit 1} END {if (NR != 2) exit 1}' $(BUILD)/sample.log
	! LD_LIBRARY_PATH="$(abspath $(BUILD))" MOCK_FAIL=1 $(BUILD)/gpu-telemetry --count 1
clean:
	rm -rf $(BUILD)
