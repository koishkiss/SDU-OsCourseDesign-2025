// filehdr.h 
//	Data structures for managing a disk file header.  
//
//	A file header describes where on disk to find the data in a file,
//	along with other information about the file (for instance, its
//	length, owner, etc.)
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#include "copyright.h"

#ifndef FILEHDR_H
#define FILEHDR_H

#include "disk.h"
#include "bitmap.h"

#define INFO_FIELD_SIZE   (int) (sizeof(int) * 2) // 文件头信息字段占用字节数
#define SECTOR_LIST_SIZE  (SectorSize - INFO_FIELD_SIZE) // 扇区索引占用字节数
#define SECTOR_LIST_NUM   (int) (SECTOR_LIST_SIZE / sizeof(int)) // 扇区索引数量

#define MAX_BYTES_NUM_ALONE (SECTOR_LIST_NUM * SectorSize) // 单个文件头可指向的最大文件字节数
#define MAX_BYTES_NUM_TOTAL (SECTOR_LIST_NUM * MAX_BYTES_NUM_ALONE) // 含二级索引时可指向的最大文件字节数

// The following class defines the Nachos "file header" (in UNIX terms,  
// the "i-node"), describing where on disk to find all of the data in the file.
// The file header is organized as a simple table of pointers to
// data blocks. 
//
// The file header data structure can be stored in memory or on disk.
// When it is on disk, it is stored in a single sector -- this means
// that we assume the size of this data structure to be the same
// as one disk sector.  Without indirect addressing, this
// limits the maximum file length to just under 4K bytes.
//
// There is no constructor; rather the file header can be initialized
// by allocating blocks for the file (if it is a new file), or by
// reading it from disk.

class FileHeader {
  public:
    bool Allocate(BitMap *bitMap, int fileSize);// Initialize a file header, 
    
    void Deallocate(BitMap *bitMap);  		// De-allocate this file's 

    int Extend(BitMap *bitMap, int additionalSize); // 扩展文件大小

    void FetchFrom(int sectorNumber); 	// Initialize file header from disk

    void WriteBack(int sectorNumber); 	// Write modifications to file header

    int ByteToSector(int offset);	// Convert a byte offset into the file

    int FileLength();			// Return the length of the file 

    void Print();			// Print the contents of the file.

  private:

    int bytesNum;			// 文件内容字节大小（不包括文件头）

    int lastModified;  // 文件最后修改时间
    
    int sectors[SECTOR_LIST_NUM];	// 磁盘扇区号数组（包括一级和二级索引扇区）

    // 根据文件内容字节数量计算需要的文件内容扇区数量
    int computeSectorNum(int byteNum) {
      return divRoundUp(byteNum, SectorSize);
    }

    // 计算给定文件内容扇区数时需要多少二级索引
    int computeSubSectorNum(int totalSectorNum) {
      return (totalSectorNum - 2) / (SECTOR_LIST_NUM - 1);
    }

    // 计算给定文件内容扇区数时需要多少直接索引
    int computeDirectSectorNum(int totalSectorNum) {
      int subSectorNum = computeSubSectorNum(totalSectorNum);
      return subSectorNum == 0 ? totalSectorNum : SECTOR_LIST_NUM - subSectorNum;
    }

    // 根据字节数分配扇区
    int allocateSectors(BitMap *bitMap, int bytes, bool complete);

    // 为二级索引分配扇区
    void allocateDirectSectors(BitMap *bitMap, int allocateBytes);

    // 为二级索引分配扇区
    void allocateDirectSectors(BitMap *bitMap, int inheritSector, int remainingAllocateBytes);

};

#endif // FILEHDR_H
