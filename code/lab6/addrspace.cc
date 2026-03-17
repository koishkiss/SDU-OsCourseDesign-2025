// addrspace.cc 
//	Routines to manage address spaces (executing user programs).
//
//	In order to run a user program, you must:
//
//	1. link with the -N -T 0 option 
//	2. run coff2noff to convert the object file to Nachos format
//		(Nachos object code format is essentially just a simpler
//		version of the UNIX executable object code format)
//	3. load the NOFF file into the Nachos file system
//		(if you haven't implemented the file system yet, you
//		don't need to do this last step)
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#include "copyright.h"
#include "system.h"
#include "addrspace.h"

//----------------------------------------------------------------------
// SwapHeader
// 	Do little endian to big endian conversion on the bytes in the 
//	object file header, in case the file was generated on a little
//	endian machine, and we're now running on a big endian machine.
//----------------------------------------------------------------------

static void SwapHeader (NoffHeader *noffH) {
	noffH->noffMagic = WordToHost(noffH->noffMagic);
	noffH->code.size = WordToHost(noffH->code.size);
	noffH->code.virtualAddr = WordToHost(noffH->code.virtualAddr);
	noffH->code.inFileAddr = WordToHost(noffH->code.inFileAddr);
	noffH->initData.size = WordToHost(noffH->initData.size);
	noffH->initData.virtualAddr = WordToHost(noffH->initData.virtualAddr);
	noffH->initData.inFileAddr = WordToHost(noffH->initData.inFileAddr);
	noffH->uninitData.size = WordToHost(noffH->uninitData.size);
	noffH->uninitData.virtualAddr = WordToHost(noffH->uninitData.virtualAddr);
	noffH->uninitData.inFileAddr = WordToHost(noffH->uninitData.inFileAddr);
}


BitMap *AddrSpace::pageBitMap = new BitMap(NumPhysPages);
int AddrSpace::currentSpaceId = 0;

//----------------------------------------------------------------------
// AddrSpace::AddrSpace
// 	Create an address space to run a user program.
//	Load the program from a file "executable", and set everything
//	up so that we can start executing user instructions.
//
//	Assumes that the object code file is in NOFF format.
//
//	First, set up the translation from program memory to physical 
//	memory.  For now, this is really simple (1:1), since we are
//	only uniprogramming, and we have a single unsegmented page table
//
//	"executable" is the file containing the object code to load into memory
//----------------------------------------------------------------------

AddrSpace::AddrSpace(OpenFile *executable) {
    // 读取NOFF头部信息
    NoffHeader noffH;
    executable->ReadAt((char *)&noffH, sizeof(noffH), 0);
    if ((noffH.noffMagic != NOFFMAGIC) && (WordToHost(noffH.noffMagic) == NOFFMAGIC)) {
        SwapHeader(&noffH);
    }

    ASSERT(noffH.noffMagic == NOFFMAGIC);

    // 进程占用的内存大小 = 代码段+初始化数据段+未初始化数据段+用户栈大小
    unsigned int size = noffH.code.size + noffH.initData.size + noffH.uninitData.size + UserStackSize;
    numPages = divRoundUp(size, PageSize);
    size = numPages * PageSize;  // 包括内存碎片的内存占用大小

    DEBUG('a', "Initializing address space, num pages %d, size %d\n", numPages, size);

    // 分配页表和物理页框
    pageTable = new TranslationEntry[numPages];
    for (unsigned int i = 0; i < numPages; i++) {
        pageTable[i].virtualPage = i;
        pageTable[i].valid = TRUE;
        pageTable[i].use = FALSE;
        pageTable[i].dirty = FALSE;
        pageTable[i].readOnly = FALSE;

        // 分配物理页框
        int physicalPage = pageBitMap->Find();
        ASSERT(physicalPage != -1); // 确保有足够的物理页框
        pageTable[i].physicalPage = physicalPage;

        // 不需要初始化物理内存为0，更符合真实系统的行为
        // bzero(&(machine->mainMemory[physicalPage * PageSize]), PageSize);
    }

    // 载入代码段和初始化数据段到内存
    LoadSegment(executable, noffH.code);
    LoadSegment(executable, noffH.initData);

    spaceId = currentSpaceId++;

    if (DebugIsEnabled('u')) {
        Print();
    }
}

// 将指定段加载到内存
void AddrSpace::LoadSegment(OpenFile *executable, Segment segment) {
    int remainSize = segment.size;
    int position = segment.inFileAddr;
    int virtualAddr = segment.virtualAddr;

    while (remainSize > 0) {
        int virtualPage = virtualAddr / PageSize; // 虚拟页号
        int pageOffset = virtualAddr % PageSize; // 虚拟页内偏移
        int physPage = pageTable[virtualPage].physicalPage; // 物理页号映射
        int physAddr = physPage * PageSize + pageOffset; // 物理地址

        // 直接把文件内容读到对应的物理内存位置
        int numBytes = numBytes > remainSize ? remainSize : PageSize - pageOffset;
        executable->ReadAt(&(machine->mainMemory[physAddr]), numBytes, position);

        remainSize -= numBytes;
        position += numBytes;
        virtualAddr += numBytes;
    }
}

//----------------------------------------------------------------------
// AddrSpace::~AddrSpace
// 	Dealloate an address space.  Nothing for now!
//----------------------------------------------------------------------

AddrSpace::~AddrSpace()
{
    for (unsigned i = 0; i < numPages; i++) {
        pageBitMap->Clear(pageTable[i].physicalPage); // 释放物理页框
    }
   delete [] pageTable;
}

//----------------------------------------------------------------------
// AddrSpace::InitRegisters
// 	Set the initial values for the user-level register set.
//
// 	We write these directly into the "machine" registers, so
//	that we can immediately jump to user code.  Note that these
//	will be saved/restored into the currentThread->userRegisters
//	when this thread is context switched out.
//----------------------------------------------------------------------

void AddrSpace::InitRegisters() {
    int i;

    for (i = 0; i < NumTotalRegs; i++) {
	    machine->WriteRegister(i, 0);
    }

    // Initial program counter -- must be location of "Start"
    machine->WriteRegister(PCReg, 0);	

    // Need to also tell MIPS where next instruction is, because
    // of branch delay possibility
    machine->WriteRegister(NextPCReg, 4);

   // Set the stack register to the end of the address space, where we
   // allocated the stack; but subtract off a bit, to make sure we don't
   // accidentally reference off the end!
    machine->WriteRegister(StackReg, numPages * PageSize - 16);
    DEBUG('a', "Initializing stack register to %d\n", numPages * PageSize - 16);
}

//----------------------------------------------------------------------
// AddrSpace::SaveState
// 	On a context switch, save any machine state, specific
//	to this address space, that needs saving.
//
//	For now, nothing!
//----------------------------------------------------------------------

void AddrSpace::SaveState() {}

//----------------------------------------------------------------------
// AddrSpace::RestoreState
// 	On a context switch, restore the machine state so that
//	this address space can run.
//
//      For now, tell the machine where to find the page table.
//----------------------------------------------------------------------

void AddrSpace::RestoreState() {
    machine->pageTable = pageTable;
    machine->pageTableSize = numPages;
}

// 根据screen.txt中给出的打印示例编写打印地址空间信息代码
void AddrSpace::Print() {
    printf("spaceID: %u\n", spaceId);
    printf("Page table dump: %d pages in total\n", numPages);
    printf("============================================\n");
    printf("VirtPage, PhysPage\n");
    for (unsigned i = 0; i < numPages; i++) {
        printf("%8u, %8d\n", pageTable[i].virtualPage, pageTable[i].physicalPage);
    }
    printf("============================================\n\n");
}

