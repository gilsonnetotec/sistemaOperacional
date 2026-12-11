TARGET = gj-tec-os.bin
KERNEL_ELF = gj-tec-os.elf
AS = as
CXX = g++
LD = ld
OBJCOPY = objcopy
CXXFLAGS = -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -O2 -Wall -Wextra -std=c++17
ASFLAGS = --64
LDFLAGS = -melf_x86_64 -z max-page-size=0x1000

objs = loader.o kernel.o main.o kernel_runtime.o cpu_faults.o cpu_fault_stubs.o graphics.o
runtime_archives = $(foreach lib,libsupc++.a libgcc_eh.a libgcc.a,$(shell $(CXX) -print-file-name=$(lib)))

$(TARGET): $(KERNEL_ELF)
	$(OBJCOPY) -O elf32-i386 $< $@

$(KERNEL_ELF): linker.ld $(objs)
	$(LD) $(LDFLAGS) -T $< -o $@ $(objs) --start-group $(runtime_archives) --end-group

%.o: %.cpp Makefile
	$(CXX) $(CXXFLAGS) -o $@ -c $<

%.o: %.s Makefile
	$(AS) $(ASFLAGS) -o $@ $<

main.o kernel.o kernel_runtime.o cpu_faults.o graphics.o: $(wildcard *.hpp)

install: $(TARGET)
	sudo cp $< /boot/$(TARGET)

clean:
	@rm -rf *.o $(TARGET) $(KERNEL_ELF)
