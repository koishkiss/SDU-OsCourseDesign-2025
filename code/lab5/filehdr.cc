// filehdr.cc 
//	Routines for managing the disk file header (in UNIX, this
//	would be called the i-node).
//
//	The file header is used to locate where on disk the 
//	file's data is stored.  We implement this as a fixed size
//	table of pointers -- each entry in the table points to the 
//	disk sector containing that portion of the file data
//	(in other words, there are no indirect or doubly indirect 
//	blocks). The table size is chosen so that the file header
//	will be just big enough to fit in one disk sector, 
//
//      Unlike in a real system, we do not keep track of file permissions, 
//	ownership, last modification date, etc., in the file header. 
//
//	A file header can be initialized in two ways:
//	   for a new file, by modifying the in-memory data structure
//	     to point to the newly allocated data blocks
//	   for a file already on disk, by reading the file header from disk
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#include <time.h>
#include "copyright.h"

#include "system.h"
#include "filehdr.h"
#include "filesys.h"

// 初始化分配
bool FileHeader::Allocate(BitMap *freeMap, int fileSize) {
    bytesNum = 0;
    return allocateSectors(freeMap, fileSize, true) != -1;
}

// 取消分配
void FileHeader::Deallocate(BitMap *freeMap) {
    int sectorNum = computeSectorNum(bytesNum);
    int subHdrNum = computeSubSectorNum(sectorNum);
    int directSectorNum = computeDirectSectorNum(sectorNum);

    // 清除直接块
    for (int i = 0; i < directSectorNum; i++) {
        ASSERT(freeMap->Test(sectors[i]));
        freeMap->Clear(sectors[i]);
    }

    // 清除二级索引块
    for (int i = SECTOR_LIST_NUM - subHdrNum; i < SECTOR_LIST_NUM; i++) {
        ASSERT(freeMap->Test(sectors[i]));
        FileHeader* subHdr = new FileHeader;
        subHdr->FetchFrom(sectors[i]);
        subHdr->Deallocate(freeMap);
        freeMap->Clear(sectors[i]);
        delete subHdr;
    }
}

// 扩展文件大小
int FileHeader::Extend(BitMap *freeMap, int additionalSize) {
    return allocateSectors(freeMap, additionalSize, false);
}

// 从扇区取出文件头数据
void FileHeader::FetchFrom(int sector) {
    synchDisk->ReadSector(sector, (char *)this);
}

// 将文件头写回扇区
void FileHeader::WriteBack(int sector) {
    lastModified = (int)time(NULL); // 写回时更新最后修改时间
    synchDisk->WriteSector(sector, (char *)this); 
}

// 找到文件中某一字节位置所在的扇区号
int FileHeader::ByteToSector(int offset) {
    int sectorNum = computeSectorNum(bytesNum);
    if (offset < MAX_BYTES_NUM_ALONE) {
        int sectorOffset = offset / SectorSize;
        int directSector = computeDirectSectorNum(sectorNum);
        if (sectorOffset < directSector) {
            DEBUG('O', "查询到 offset %d 在扇区 %d\n", offset, sectors[sectorOffset]);
            return sectors[sectorOffset]; // 要寻找的扇区号记录在直接块范围内
        }
        // 否则在二级索引块的第一块
        FileHeader* subHdr = new FileHeader;
        subHdr->FetchFrom(sectors[sectorOffset]);
        int sec = subHdr->sectors[0];
        delete subHdr;
        DEBUG('O', "查询到 offset %d 在扇区 %d 于二级索引 %d[0] 下\n", offset, sec, sectors[sectorOffset]);
        return sec;
    }

    // 在二级索引中查询偏移扇区号
    offset -= MAX_BYTES_NUM_ALONE;
    int offsetHdr = offset / (MAX_BYTES_NUM_ALONE - SectorSize) + 1;
    FileHeader* subHdr = new FileHeader;
    int subHdrSec = sectors[SECTOR_LIST_NUM - offsetHdr];
    subHdr->FetchFrom(subHdrSec);
    int index = (offset % (MAX_BYTES_NUM_ALONE - SectorSize)) / SectorSize + 1;
    int sec = subHdr->sectors[index];
    delete subHdr;
    DEBUG('O', "查询到 offset %d 在扇区 %d 于二级索引 %d[%d] 下，现有 %d bytes\n", 
            offset + MAX_BYTES_NUM_ALONE, sec, subHdrSec, index, bytesNum);
    return sec;
}

// 获取文件长度（字节数）
int FileHeader::FileLength() {
    return bytesNum;
}

// 打印详细的文件信息
void FileHeader::Print() {
    int i, j, k;
    
    int sectorNum = computeSectorNum(bytesNum);
    int subHdrNum = computeSubSectorNum(sectorNum);
    int directSectorNum = computeDirectSectorNum(sectorNum);

    printf("======================================================================\n");
    printf("*FileHeader contents:\n");
    printf("-> Content Size: %d bytes\n", bytesNum);
    printf("-> Last Modified Time: %s", ctime((time_t*)&lastModified));
    printf("-> Blocks: [ ");
    for (i = 0; i < directSectorNum + subHdrNum; i++) {
        printf("%d ", sectors[i]);
    }
    printf("] %d blocks\n", directSectorNum + subHdrNum);

    printf("-> Direct Blocks: [ "); // 打印直接索引块
    for (i = 0; i < directSectorNum; i++) {
        printf("%d ", sectors[i]);
    }
    int directBytesNum = directSectorNum * SectorSize > bytesNum ? bytesNum : directSectorNum * SectorSize;
    printf("] %d bytes %d direct blocks\n", directBytesNum, directSectorNum);

    if (subHdrNum == 0) {
        printf("-> Sub Blocks: nil\n");
    } else {
        printf("-> Sub Blocks: \n"); // 打印二级索引块及其子块
        for (i = SECTOR_LIST_NUM - 1; i >= SECTOR_LIST_NUM - subHdrNum; i--) {
            printf("   - %d->[ ", sectors[i]);
            FileHeader* subHdr = new FileHeader;
            subHdr->FetchFrom(sectors[i]);
            int subDirectSectorNum = computeDirectSectorNum(computeSectorNum(subHdr->bytesNum));
            for (j = 0; j < subDirectSectorNum; j++) {
                printf("%d ", subHdr->sectors[j]);
            }
            printf("] %d bytes %d direct blocks\n", subHdr->bytesNum, subDirectSectorNum);
            delete subHdr;
        }
    }

    printf("*File contents:\n");
    char *data = new char[SectorSize];
    k = 0;
    for (int i = 0; i < directSectorNum + subHdrNum; i++) {
        if (i < directSectorNum) {
	        synchDisk->ReadSector(sectors[i], data);
        } else {
            FileHeader* subHdr = new FileHeader;
            subHdr->FetchFrom(sectors[i]);
	        synchDisk->ReadSector(subHdr->sectors[0], data);
            delete subHdr;
        }
        for (j = 0; (j < SectorSize) && (k < bytesNum); j++, k++) {
	        if ('\040' <= data[j] && data[j] <= '\176') printf("%c", data[j]);
            else printf("\\%x", (unsigned char)data[j]);
	    }
    }

    for (i = SECTOR_LIST_NUM - 1; i >= SECTOR_LIST_NUM - subHdrNum; i--) {
        FileHeader* subHdr = new FileHeader;
        subHdr->FetchFrom(sectors[i]);
        int subDirectSectorNum = computeDirectSectorNum(computeSectorNum(subHdr->bytesNum));
        for (j = 1; j < subDirectSectorNum; j++) {
	        synchDisk->ReadSector(subHdr->sectors[j], data);
            for (int c = 0; c < SectorSize && k < bytesNum; c++, k++) {
                if ('\040' <= data[c] && data[c] <= '\176') printf("%c", data[c]);
                else printf("\\%x", (unsigned char)data[c]);
            }
        }
        delete subHdr;
    }

    delete [] data;
    printf("\n======================================================================\n\n");
}

// 根据字节数分配扇区
int FileHeader::allocateSectors(BitMap *bitMap, int bytes, bool complete) {
    // 字节数非正，不进行分配
    if (bytes <= 0) {
        return 0;
    }

    int expectedByteNum = bytesNum + bytes; // 预期分配后的文件字节数
    if (expectedByteNum > MAX_BYTES_NUM_TOTAL) {
        if (complete) return -1; // 超出文件最大字节数时分配失败
        expectedByteNum = MAX_BYTES_NUM_TOTAL;
    }
    int expectedSectorNum = computeSectorNum(expectedByteNum); // 预期分配后文件内容占用的扇区数
    int expectedSubSectorNum = computeSubSectorNum(expectedSectorNum); // 预期分配后文件二级索引扇区数

    int oldByteNum = bytesNum; // 旧文件字节数
    int oldSectorNum = computeSectorNum(oldByteNum); // 旧文件内容占用的扇区数
    int oldSubSectorNum = computeSubSectorNum(oldSectorNum); // 旧文件二级索引扇区数

    // 预期要分配的扇区数 = 预期文件内容占用扇区数 + 预期二级索引扇区数 - 旧文件内容占用扇区数 - 旧二级索引扇区数
    int expectedAllocateSectors = expectedSectorNum + expectedSubSectorNum - oldSectorNum - oldSubSectorNum; 
    int freeSectors = bitMap->NumClear(); // 磁盘可用空闲扇区数

    // 剩余扇区数不足
    if (freeSectors < expectedAllocateSectors) {
        if (complete) return -1; // 空闲扇区数不足时分配失败
        if (freeSectors == 0) return 0; // 无空间可分配

        // 重新选定实际要分配的扇区数
        int totalSectors = freeSectors + oldSectorNum + oldSubSectorNum; // 该文件当前可占用的总扇区数
        expectedSubSectorNum = (totalSectors - 1) / SECTOR_LIST_NUM;
        expectedSectorNum = totalSectors - expectedSubSectorNum;
        expectedByteNum = expectedSectorNum * SectorSize;
        if (expectedSectorNum != 0 && (totalSectors % SECTOR_LIST_NUM) == 1) {
            expectedSubSectorNum--;
        }
    }

    int newByteNum = expectedByteNum;
    int allocateByteNum = newByteNum - oldByteNum;
    int oldDirectSectorNum = computeDirectSectorNum(oldSectorNum);
    int newDirectSectorNum = expectedSectorNum > SECTOR_LIST_NUM ? SECTOR_LIST_NUM : expectedSectorNum;

    if (oldSubSectorNum == 0) {
        // 当此前并没有二级索引扇区，先分配满直接索引扇区
        int allocate = oldSectorNum * SectorSize - oldByteNum;
        for (int i = oldDirectSectorNum; allocate < allocateByteNum && i < newDirectSectorNum; i++) {
            sectors[i] = bitMap->Find();
            allocate += SectorSize;
            DEBUG('o',"分配直接索引 %d 在下标 %d\n", sectors[i], i);
        }
        allocate = allocate > allocateByteNum ? allocateByteNum : allocate;
        allocateByteNum -= allocate;
        DEBUG('o', "旧直接索引数量: %d，新直接索引数量: %d，分配字节数：%d，剩余未分配字节数：%d\n", 
                oldDirectSectorNum, newDirectSectorNum, allocate, allocateByteNum);
    } else {
        // 否则检查最后一个二级索引扇区剩余的空间
        DEBUG('o', "在 %d 下标处检查二级索引剩余空间：\n", SECTOR_LIST_NUM - oldSubSectorNum);
        int lastSubSector = sectors[SECTOR_LIST_NUM - oldSubSectorNum];
        FileHeader* lastSubHdr = new FileHeader;
        lastSubHdr->FetchFrom(lastSubSector);

        int oldLastSubSectorBytes = lastSubHdr->FileLength();
        int allocate = (MAX_BYTES_NUM_ALONE - oldLastSubSectorBytes) > allocateByteNum ?
                allocateByteNum : (MAX_BYTES_NUM_ALONE - oldLastSubSectorBytes);
        
        lastSubHdr->allocateDirectSectors(bitMap, allocate);
        lastSubHdr->WriteBack(lastSubSector);
        allocateByteNum -= allocate;
        delete lastSubHdr;
        DEBUG('o', "二级索引 %d 已使用bytes：%d，现分配：%d，分配后剩余未分配：%d\n", 
                lastSubSector, oldLastSubSectorBytes, allocate, allocateByteNum);
    }

    if (allocateByteNum <= 0) {
        bytesNum = newByteNum;
        return newByteNum - oldByteNum;
    }

    // 目前情况：直接索引扇区分配完毕、原先最后一个二级索引扇区已分配完毕到达上限，接下来创建新二级索引扇区并分配字节空间
    int subSectorIndex = SECTOR_LIST_NUM - oldSubSectorNum;
    int maxBytesAllocatedToSub = MAX_BYTES_NUM_ALONE - SectorSize;
    while (allocateByteNum > 0) {
        subSectorIndex--;
        int allocate = maxBytesAllocatedToSub > allocateByteNum ? allocateByteNum : maxBytesAllocatedToSub;
        FileHeader* subHdr = new FileHeader;
        int subSector = bitMap->Find();
        DEBUG('o', "分配二级索引 %d 在下标 %d，继承直接索引块 %d 并分配 %d 字节\n", 
                subSector, subSectorIndex, sectors[subSectorIndex], allocate);
        subHdr->allocateDirectSectors(bitMap, sectors[subSectorIndex], allocate);
        sectors[subSectorIndex] = subSector;
        subHdr->WriteBack(subSector);
        allocateByteNum -= allocate;
        delete subHdr;
    }

    bytesNum = newByteNum;
    if (DebugIsEnabled('O')) Print();
    return newByteNum - oldByteNum;
}

// 为二级索引分配直接索引扇区
void FileHeader::allocateDirectSectors(BitMap *bitMap, int allocateBytes) {
    if (allocateBytes <= 0) return;

    int oldByteNum = bytesNum; // 旧文件字节数
    int oldSectorNum = computeSectorNum(oldByteNum); // 旧文件内容占用的扇区数
    int oldDirectSectorNum = computeDirectSectorNum(oldSectorNum); // 旧文件直接索引扇区数

    int newByteNum = bytesNum + allocateBytes; // 分配后的文件字节数
    int newSectorNum = computeSectorNum(newByteNum); // 分配后文件内容占用的扇区数
    int newDirectSectorNum = computeDirectSectorNum(newSectorNum); // 分配后文件二级索引扇区数

    for (int i = oldDirectSectorNum; i < newDirectSectorNum; i++) {
        sectors[i] = bitMap->Find();
        // DEBUG('o', "分配索引 %d 到下标 %d\n", sectors[i], i);
    }

    bytesNum = newByteNum;
}

// 为二级索引分配直接索引扇区
void FileHeader::allocateDirectSectors(BitMap *bitMap, int inheritSector, int remainingAllocateBytes) {
    sectors[0] = inheritSector;
    bytesNum = SectorSize;
    allocateDirectSectors(bitMap, remainingAllocateBytes);
}
