TARGET = gj-tec-os.bin
KERNEL_ELF = gj-tec-os.elf
AS = as
CXX = g++
LD = ld
OBJCOPY = objcopy
CXXFLAGS = -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -O2 -Wall -Wextra -std=c++17
ASFLAGS = --64
NETWORK_CPPFLAGS = -DMBEDTLS_CONFIG_FILE='"network/mbedtls_config.h"' -DMBEDTLS_TEST_SW_INET_PTON -I. -Inetwork -Inetwork/arch -Ithird_party/lwip/src/include -Ithird_party/mbedtls/include
NETWORK_CFLAGS = -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -fno-builtin -ffunction-sections -fdata-sections -O2 -std=gnu99 $(NETWORK_CPPFLAGS)
LDFLAGS = -melf_x86_64 -z max-page-size=0x1000 --gc-sections

lwip_sources = $(wildcard third_party/lwip/src/core/*.c third_party/lwip/src/core/ipv4/*.c) \
	$(wildcard third_party/lwip/src/netif/ethernet.c third_party/lwip/src/apps/http/http_client.c \
	third_party/lwip/src/apps/altcp_tls/*.c)
mbedtls_sources = $(wildcard third_party/mbedtls/library/*.c)
third_party_sources = $(lwip_sources) $(mbedtls_sources)
third_party_objs = $(patsubst %.c,.build/%.o,$(third_party_sources))
network_objs = network/rtl8139.o network/platform.o network/packet_filter.o network/stack.o network/libc.o network/ca_bundle.o
objs = loader.o kernel.o main.o kernel_runtime.o cpu_faults.o cpu_fault_stubs.o graphics.o \
	$(network_objs) $(third_party_objs)
runtime_archives = $(foreach lib,libsupc++.a libgcc_eh.a libgcc.a,$(shell $(CXX) -print-file-name=$(lib)))

$(TARGET): $(KERNEL_ELF)
	$(OBJCOPY) -O elf32-i386 $< $@

$(KERNEL_ELF): linker.ld $(objs)
	$(LD) $(LDFLAGS) -T $< -o $@ $(objs) --start-group $(runtime_archives) --end-group

%.o: %.cpp Makefile
	$(CXX) $(CXXFLAGS) -o $@ -c $<

%.o: %.s Makefile
	$(AS) $(ASFLAGS) -o $@ $<

network/%.o: CXXFLAGS += $(NETWORK_CPPFLAGS) -ffunction-sections -fdata-sections
network/libc.o: CXXFLAGS += -fno-builtin

.build/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(NETWORK_CFLAGS) -w -MMD -MP -MF $(@:.o=.d) -c $< -o $@

main.o kernel.o kernel_runtime.o cpu_faults.o graphics.o: $(wildcard *.hpp)
main.o: network/network.hpp

install: $(TARGET)
	sudo cp $< /boot/$(TARGET)

.PHONY: test
test: .build/tests/firewall_tests .build/tests/network_packet_tests .build/tests/network_libc_tests
	.build/tests/firewall_tests
	.build/tests/network_packet_tests
	.build/tests/network_libc_tests

.build/tests/firewall_tests: tests/firewall_tests.cpp firewall.hpp Makefile
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror $< -o $@

.build/tests/network_packet_tests: tests/network_packet_tests.cpp network/packet_filter.cpp network/packet_filter.hpp firewall.hpp Makefile
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/network_packet_tests.cpp network/packet_filter.cpp -o $@

.build/tests/network_libc_tests: tests/network_libc_tests.cpp network/libc.cpp Makefile
	@mkdir -p $(@D)
	$(CXX) -std=c++17 -fno-builtin -Wall -Wextra -Werror tests/network_libc_tests.cpp network/libc.cpp -o $@

-include $(third_party_objs:.o=.d)

clean:
	@rm -rf *.o network/*.o $(TARGET) $(KERNEL_ELF) .build
