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
    unsigned int size = noffH.code.size 
                      + noffH.initData.size 
                      + noffH.uninitData.size 
                      + UserStackSize;
    numPages = divRoundUp(size, PageSize);
    size = numPages * PageSize;  // 包括内存碎片的内存占用大小

    DEBUG('a', "Initializing address space, num pages %d, size %d\n", numPages, size);

    // 初始化页表（初始全部标为无效），采用纯按需调页
    pageTable = new TranslationEntry[numPages];
    for (unsigned int i = 0; i < numPages; i++) {
        pageTable[i].virtualPage = i;
        pageTable[i].valid = FALSE;   // 按需加载，初始无效
        pageTable[i].use = FALSE;
        pageTable[i].dirty = FALSE;
        pageTable[i].readOnly = FALSE;
        pageTable[i].physicalPage = -1;
    }

    // 为该用户程序分配序号
    spaceId = currentSpaceId++;

    // 为用户程序在磁盘设置交换区
    char swapName[20];
    sprintf(swapName, "Swap%d", spaceId);
    fileSystem->Create(swapName, 0);
    swap = fileSystem->Open(swapName);
    if (swap == NULL) ASSERT(FALSE);

    // 初始化交换区
    char* stuff = new char[SectorSize];
    for (int i = 0; i < numPages; i++) {
        // 由于nachos中PageSize和SectorSize是对齐的，因此无需进一步转化，后同
        swap->Write(stuff, PageSize);
        stats->numDiskWrites++; // 统计写入交换区的扇区数
    }
    delete stuff;

    DEBUG('v', "init swap space %s\n", swapName);

    // 直接将可执行文件内容全量写入 swap
    LoadSegment(executable, noffH.code); // 写入代码段
    LoadSegment(executable, noffH.initData); // 写入数据段

    fifo_full = FALSE;
    fifo_ptr = 0;

    if (DebugIsEnabled('u')) {
        Print();
    } else if (DebugIsEnabled('v')) {
        printf("Max frames per user process: %d, Page replacement algorithm: FIFO\n", MaxPhysPages);
        Print();
    }
}

// 将指定段加载到交换区
void AddrSpace::LoadSegment(OpenFile *executable, Segment segment) {
    int remainBytes = segment.size;
    int inFileAddr = segment.inFileAddr;
    int virtualAddr = segment.virtualAddr;

    char* buff = new char[SectorSize];  // 加载缓冲区
    while (remainBytes > 0) {
        int loadBytes = SectorSize > remainBytes ? remainBytes : SectorSize;
        executable->ReadAt(buff, loadBytes, inFileAddr);
        swap->WriteAt(buff, loadBytes, virtualAddr);

        remainBytes -= loadBytes;
        inFileAddr += loadBytes;
        virtualAddr += loadBytes;

        stats->numDiskReads++; // 统计从源文件读出的扇区数
        stats->numDiskWrites++; // 统计写入交换区的扇区数
    }
    delete buff;
}

//----------------------------------------------------------------------
// AddrSpace::~AddrSpace
// 	Dealloate an address space.  Nothing for now!
//----------------------------------------------------------------------

AddrSpace::~AddrSpace() {
    // 释放物理页框
    if (fifo_full) {
        for (int i = 0; i < MaxPhysPages; i++)
            pageBitMap->Clear(pageTable[fifo_list[i]].physicalPage);
    } else {
        for (int i = 0; i < fifo_ptr; i++) 
            pageBitMap->Clear(pageTable[fifo_list[i]].physicalPage);
    }
    delete [] pageTable;

    char swapName[20];
    sprintf(swapName, "Swap%d", spaceId);
    fileSystem->Remove(swapName);
    delete swap;
}

// 将指定虚拟页换出到交换区
void AddrSpace::SwapOut(TranslationEntry &PageEntry) {
    int phys = PageEntry.physicalPage;
    if (phys == -1) {
        printf("Error: victim page has no physical page!\n");
        ASSERT(FALSE);
    }

    if (PageEntry.dirty) {
        swap->WriteAt(
            &machine->mainMemory[phys * PageSize],
            SectorSize,
            PageEntry.virtualPage * PageSize
        );
        DEBUG('v', "Write back victim page %d to disk\n", PageEntry.virtualPage);
        stats->numDiskWrites++; // 写磁盘次数增加
        stats->numPageWrites++; // 写回页增加
    }

    PageEntry.physicalPage = -1;
    PageEntry.valid = FALSE;
    PageEntry.use = FALSE;
    PageEntry.dirty = FALSE;
}

// 从交换区加载指定虚拟页到物理页 phys
void AddrSpace::LoadFromSwap(TranslationEntry &PageEntry, int phys) {
    if (phys < 0) return;
    swap->ReadAt(
        &machine->mainMemory[phys * PageSize],
        SectorSize,
        PageEntry.virtualPage * PageSize
    );
    PageEntry.physicalPage = phys;
    PageEntry.valid = TRUE;
    PageEntry.use = FALSE;
    PageEntry.dirty = FALSE;
    PageEntry.readOnly = FALSE;
    stats->numDiskReads++; // 读磁盘数增加
}

// 处理页错误（采用本地 FIFO 置换，固定帧数 residentCount <= MaxPhysPages）
void AddrSpace::HandlePageFault(int faultAddr) {
    // 若已有效则无需处理
    int vpn = faultAddr / PageSize;
    if (pageTable[vpn].valid) return;

    // 若 FIFO 队列已满
    int phys;
    if (fifo_full) {
        TranslationEntry &victimPage = pageTable[fifo_list[fifo_ptr]];
        phys = victimPage.physicalPage;
        DEBUG('v', "Swap page %d out, demand page %d in(frame %d)\n", 
            fifo_list[fifo_ptr], vpn, phys);
        // 若被替换页面为脏，则写回到交换区
        SwapOut(victimPage);
    } else {
        phys = pageBitMap->Find();
        DEBUG('v', "Demand page %d in(frame %d)\n", vpn, phys);
        if (phys == -1) {
            printf("Error: no free physical pages available!\n");
            ASSERT(FALSE);
        }
        fifo_full = fifo_ptr == (MaxPhysPages - 1);
    }
    
    // 从交换区加载新页
    TranslationEntry &newPage = pageTable[vpn];
    LoadFromSwap(newPage, phys);
    fifo_list[fifo_ptr] = vpn;
    fifo_ptr = (fifo_ptr + 1) % MaxPhysPages;

    stats->numPageFaults++;

    if (DebugIsEnabled('v')) {
        Print();
    }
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
// 根据 n7screen.txt 输出格式打印地址空间信息（含页表状态）
void AddrSpace::Print() {
    printf("SpaceId: %u, Page table dump: %d pages in total\n", spaceId, numPages);
    printf("===============================\n");
    printf(" Page, Frame, Valid, Use, Dirty\n");
    for (unsigned i = 0; i < numPages; i++) {
        int frame = pageTable[i].physicalPage;
        int valid = pageTable[i].valid ? 1 : 0;
        int use = pageTable[i].use ? 1 : 0;
        int dirty = pageTable[i].dirty ? 1 : 0;
        printf("%5u, %5d, %5d, %3d, %5d\n", pageTable[i].virtualPage, frame, valid, use, dirty);
    }
    printf("===============================\n\n");
}

