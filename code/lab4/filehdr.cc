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

//----------------------------------------------------------------------
// FileHeader::Allocate
// 	Initialize a fresh file header for a newly created file.
//	Allocate data blocks for the file out of the map of free disk blocks.
//	Return FALSE if there are not enough free blocks to accomodate
//	the new file.
//
//	"freeMap" is the bit map of free disk sectors
//	"fileSize" is the bit map of free disk sectors
//----------------------------------------------------------------------

bool
FileHeader::Allocate(BitMap *freeMap, int fileSize)
{ 
    numBytes = fileSize;
    int numSectors  = this->numSectors();
    if (freeMap->NumClear() < numSectors) {
	    return FALSE;		// not enough space
    }

    for (int i = 0; i < numSectors; i++) {
	    dataSectors[i] = freeMap->Find();
    }

    return TRUE;
}

//----------------------------------------------------------------------
// FileHeader::Deallocate
// 	De-allocate all the space allocated for data blocks for this file.
//
//	"freeMap" is the bit map of free disk sectors
//----------------------------------------------------------------------

void 
FileHeader::Deallocate(BitMap *freeMap)
{
    int numSectors = this->numSectors();
    for (int i = 0; i < numSectors; i++) {
        ASSERT(freeMap->Test((int) dataSectors[i]));  // ought to be marked!
        freeMap->Clear((int) dataSectors[i]);
    }
}

// 扩展文件大小
int FileHeader::Extend(BitMap *freeMap, int additionalSize) {
    // 扩展大小非正时不进行扩展
    if (additionalSize <= 0) {
        return 0;
    }

    int oldNumBytes = numBytes;
    int oldSectorsNum = this->numSectors(); // 原来占用的扇区数
    int expectedNumBytes = numBytes + additionalSize; // 预计扩展后的文件大小
    int expectedNumSectors = divRoundUp(expectedNumBytes, SectorSize); // 预计扩展后占用的扇区数

    int expectedSectors = expectedNumSectors - oldSectorsNum; // 预计要扩展的扇区数
    int fileRestSectors = NumDirect - oldSectorsNum; // 文件还可扩展的扇区数
    int freeSectors = freeMap->NumClear(); // 可用空闲扇区数

    // 当可可扩展扇区数和空闲扇区数均足够时，扩展指定的字节数
    if (expectedSectors <= fileRestSectors && expectedSectors <= freeSectors) {
        // 分配新的数据块
        for (int i = oldSectorsNum; i < expectedNumSectors; i++) {
            dataSectors[i] = freeMap->Find();
        }

        numBytes = expectedNumBytes; // 更新文件大小
    }

    // 否则只能扩展有限的字节数
    else {
        // 分配新的数据块
        int newSectorsNum = oldSectorsNum + min(fileRestSectors, freeSectors);
        for (int i = oldSectorsNum; i < newSectorsNum; i++) {
            dataSectors[i] = freeMap->Find();
        }

        numBytes = newSectorsNum * SectorSize; // 更新文件大小
    }

    return numBytes - oldNumBytes; // 返回实际扩展的字节数
}

//----------------------------------------------------------------------
// FileHeader::FetchFrom
// 	Fetch contents of file header from disk. 
//
//	"sector" is the disk sector containing the file header
//----------------------------------------------------------------------

void
FileHeader::FetchFrom(int sector)
{
    synchDisk->ReadSector(sector, (char *)this);
}

//----------------------------------------------------------------------
// FileHeader::WriteBack
// 	Write the modified contents of the file header back to disk. 
//
//	"sector" is the disk sector to contain the file header
//----------------------------------------------------------------------

void
FileHeader::WriteBack(int sector)
{
    lastModified = (int)time(NULL); // 写回时更新最后修改时间
    synchDisk->WriteSector(sector, (char *)this); 
}

//----------------------------------------------------------------------
// FileHeader::ByteToSector
// 	Return which disk sector is storing a particular byte within the file.
//      This is essentially a translation from a virtual address (the
//	offset in the file) to a physical address (the sector where the
//	data at the offset is stored).
//
//	"offset" is the location within the file of the byte in question
//----------------------------------------------------------------------

int
FileHeader::ByteToSector(int offset)
{
    return(dataSectors[offset / SectorSize]);
}

//----------------------------------------------------------------------
// FileHeader::FileLength
// 	Return the number of bytes in the file.
//----------------------------------------------------------------------

int
FileHeader::FileLength()
{
    return numBytes;
}

//----------------------------------------------------------------------
// FileHeader::Print
// 	Print the contents of the file header, and the contents of all
//	the data blocks pointed to by the file header.
//----------------------------------------------------------------------

void
FileHeader::Print()
{
    int i, j, k;
    char *data = new char[SectorSize];

    printf("====================================================\n");
    printf("FileHeader contents:\n");
    printf("-> Content Size: %d bytes\n", numBytes);
    printf("-> Last Modified Time: %s", ctime((time_t*)&lastModified));
    printf("-> Used Blocks: ");
    int numSectors = this->numSectors();
    for (i = 0; i < numSectors; i++) {
        printf("%d ", dataSectors[i]);
    }
    printf("\n");

    printf("File contents:\n");
    for (i = k = 0; i < numSectors; i++) {
	    synchDisk->ReadSector(dataSectors[i], data);
        for (j = 0; (j < SectorSize) && (k < numBytes); j++, k++) {
	        if ('\040' <= data[j] && data[j] <= '\176')   // isprint(data[j])
		        printf("%c", data[j]);
            else 
                printf("\\%x", (unsigned char)data[j]);
	    }
        printf("\n"); 
    }

    printf("====================================================\n");
    delete [] data;
}
