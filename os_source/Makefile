CXX=g++
OSFLAGS=-m32 -march=i386 -ffreestanding -fno-pic -fno-pie -fno-exceptions -fno-rtti -fno-stack-protector \
  -fno-asynchronous-unwind-tables -fno-tree-loop-distribute-patterns -fno-threadsafe-statics -mgeneral-regs-only -O2
SRC=os/start.S $(addprefix os/,kernel.cpp fs.cpp gfx3d.cpp icons.cpp ui.cpp phone.cpp home.cpp shell.cpp demos.cpp apps.cpp tools.cpp wifi.cpp browser.cpp files.cpp viewers.cpp music.cpp) os/icons_blob.S
all: flyos.bin flyemu-headless sd.img
flyos.bin: $(SRC) os/*.h os/link.ld ../src/hw.h os/icons.fic
	rm -rf build && mkdir -p build
	for f in $(SRC); do $(CXX) $(OSFLAGS) -c $$f -o build/$$(basename $$f).o || exit 1; done
	ld -m elf_i386 -z noexecstack --no-warn-rwx-segments -T os/link.ld build/*.o -o build/flyos.elf
	objcopy -O binary build/flyos.elf flyos.bin
os/icons.fic: tools/mkicons.py
	python3 tools/mkicons.py iconsrc os/icons.fic
flyemu-headless: ../src/headless.cpp ../src/board.h ../src/gpu.h ../src/cpu.h ../src/hw.h
	$(CXX) -std=c++17 -O2 ../src/headless.cpp -o flyemu-headless -pthread
hello.fly: apps/hello.cpp apps/app.ld
	mkdir -p build
	$(CXX) $(OSFLAGS) -c apps/hello.cpp -o build/hello.app
	ld -m elf_i386 -T apps/app.ld build/hello.app -o build/hello.elf
	objcopy -O binary build/hello.elf hello.fly
sd.img: hello.fly tools/mkdisk.py sdcard/*
	python3 tools/mkdisk.py sd.img sdcard/* hello.fly
screenshots: all
	mkdir -p screenshots
	cp sd.img build/test.img
	./flyemu-headless flyos.bin build/test.img ../fonts tools/demo.txt screenshots
clean:
	rm -rf build screenshots flyos.bin flyemu-headless hello.fly sd.img
