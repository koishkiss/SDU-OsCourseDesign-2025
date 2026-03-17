// addrspace.h 
//	Data structures to keep track of executing user programs 
//	(address spaces).
//
//	For now, we don't keep any information about address spaces.
//	The user level CPU state is saved and restored in the thread
//	executing the user program (see thread.h).
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#ifndef ADDRSPACE_H
#define ADDRSPACE_H

#include "copyright.h"
#include "filesys.h"
#include "bitmap.h"
#include "machine.h"
#include "noff.h"

#define UserStackSize		1024 	// increase this as necessary!
#define MaxPhysPages    5  // 每个地址空间最多使用的物理页框数

class AddrSpace {
  public:
    AddrSpace(OpenFile *executable);	// Create an address space,
					// initializing it with the program
					// stored in the file "executable"
    ~AddrSpace();			// De-allocate an address space

    void InitRegisters();		// Initialize user-level CPU registers,
					// before jumping to user code

    void SaveState();			// Save/restore address space-specific
    void RestoreState();		// info on a context switch 

    // 打印地址空间信息（页表）
    void Print();

    int GetSpaceId() const { return spaceId; }

    void HandlePageFault(int faultAddr); // 处理页错误异常

  private:
    static BitMap *pageBitMap; // 用于分配物理页框的位图
    static int currentSpaceId; // 当前分配的最大空间ID

    TranslationEntry *pageTable;
    unsigned int numPages;
    int spaceId;

    int fifo_list[MaxPhysPages]; // 记录内存中的页号顺序
    int fifo_ptr;           // FIFO 指针，指向下一个被替换的位置
    bool fifo_full;         // FIFO 队列是否已被填满

    OpenFile* swap; // 用户程序的磁盘交换区

    void LoadSegment(OpenFile *executable, Segment segment); // 将指定段加载到交换区
    void SwapOut(TranslationEntry &virtualPage); // 将指定虚拟页写回交换区
    void LoadFromSwap(TranslationEntry &virtualPage, int phys);    // 从交换区加载指定虚拟页
};

#endif // ADDRSPACE_H
