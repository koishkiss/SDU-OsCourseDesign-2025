// fstest.cc 
//	Simple test routines for the file system.  
//
//	We implement:
//	   Copy -- copy a file from UNIX to Nachos
//	   Print -- cat the contents of a Nachos file 
//	   Perftest -- a stress test for the Nachos file system
//		read and write a really large file in tiny chunks
//		(won't work on baseline system!)
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#include "copyright.h"

#include "filehdr.h"
#include "utility.h"
#include "filesys.h"
#include "system.h"
#include "thread.h"
#include "disk.h"
#include "stats.h"

#include "directory.h"


#define TransferSize 	10 	// make it small, just to be difficult

//----------------------------------------------------------------------
// Copy
// 	Copy the contents of the UNIX file "from" to the Nachos file "to"
//----------------------------------------------------------------------

void
Copy(char *from, char *to)
{
    FILE *fp;
    OpenFile* openFile;
    int amountRead, fileLength;
    char *buffer;

// Open UNIX file
    if ((fp = fopen(from, "r")) == NULL) {	 
	printf("Copy: couldn't open input file %s\n", from);
	return;
    }

// Figure out length of UNIX file
    fseek(fp, 0, 2);		
    fileLength = ftell(fp);
    fseek(fp, 0, 0);

// Create a Nachos file of the same length
    DEBUG('f', "Copying file %s, size %d, to file %s\n", from, fileLength, to);
    if (!fileSystem->Create(to, fileLength)) {	 // Create Nachos file
	printf("Copy: couldn't create output file %s\n", to);
	fclose(fp);
	return;
    }
    
    openFile = fileSystem->Open(to);
    ASSERT(openFile != NULL);
    
// Copy the data in TransferSize chunks
    buffer = new char[TransferSize];
    while ((amountRead = fread(buffer, sizeof(char), TransferSize, fp)) > 0)
	openFile->Write(buffer, amountRead);	
    delete [] buffer;

// Close the UNIX and the Nachos files
    delete openFile;
    fclose(fp);
}


//----------------------------------------------------------------------
// Append
// 	Append the contents of the UNIX file "from" to the Nachos file "to".
//        if  "half" is non-zero, start at the middle of file "to" to
//        appending the contents of "from"; Otherwise, do real appneding
//        after the end of file "to".
//
//      If Nachos file "to" does not exist, create the nachos file 
//         "to" with lengh 0, then append the contents of UNIX file 
//         "from" to the end of it.
//----------------------------------------------------------------------

void
Append(char *from, char *to, int half)
{
    FILE *fp;
    OpenFile* openFile;
    int amountRead, fileLength;
    char *buffer;

//  start position for appending
    int start;

// Open UNIX file
    if ((fp = fopen(from, "r")) == NULL) {	 
	printf("Copy: couldn't open input file %s\n", from);
	return;
    }

// Figure out length of UNIX file
    fseek(fp, 0, 2);		
    fileLength = ftell(fp);
    fseek(fp, 0, 0);

    if (fileLength == 0) 
    {
	printf("Append: nothing to append from file %s\n", from);
	return;
    }
	 
    if ( (openFile = fileSystem->Open(to)) == NULL)
    {
	// file "to" does not exits, then create one
	if (!fileSystem->Create(to, 0)) 
	{
	    printf("Append: couldn't create the file %s to append\n", to);
	    fclose(fp);
	    return;
	}
	openFile = fileSystem->Open(to);
    }

    ASSERT(openFile != NULL);
    // append from position "start"
    start = openFile->Length();
    if (half) start = start / 2;
    openFile->Seek(start);
    
// Append the data in TransferSize chunks
    buffer = new char[TransferSize];
    while ((amountRead = fread(buffer, sizeof(char), TransferSize, fp)) > 0) 
    {
        int result;
//	printf("start value: %d,  amountRead %d, ", start, amountRead);
//	result = openFile->WriteAt(buffer, amountRead, start);
	result = openFile->Write(buffer, amountRead);
//	printf("result of write: %d\n", result);
	ASSERT(result == amountRead);
//	start += amountRead;
//	ASSERT(start == openFile->Length());
    }
    delete [] buffer;

//  Write the inode back to the disk, because we have changed it
//  openFile->WriteBack();
//  printf("inodes have been written back\n");
    
// Close the UNIX and the Nachos files
    delete openFile;
    fclose(fp);
}

//----------------------------------------------------------------------
// NAppend
// 	NAppend is the same as Append except that the "from" file is a
//         Nachos file instead of a UNIX file. It appends the contents
//         of Nachos file "from" to the end of Nachos file "to".

//      If Nachos file "to" does not exist, create the Nachos file 
//         "to" with lengh 0, then append the contents of Nachos file 
//         "from" to the end of it.
//----------------------------------------------------------------------

void
NAppend(char *from, char *to)
{
    OpenFile* openFileFrom;
    OpenFile* openFileTo;
    int amountRead, fileLength;
    char *buffer;

    //  start position for appending
    int start;

    if (!strncmp(from, to, FileNameMaxLen))
    {
	//  "from" should be the same as "to"
	printf("NAppend: should be different files\n");
	return;
    }

    if ( (openFileFrom = fileSystem->Open(from)) == NULL)
    {
	// file "from" does not exits, give up
	printf("NAppend:  file %s does not exist\n", from);
	return;
    }

    fileLength = openFileFrom->Length();
    if (fileLength == 0) 
    {
	printf("NAppend: nothing to append from file %s\n", from);
	return;
    }
	 
    if ( (openFileTo = fileSystem->Open(to)) == NULL)
    {
	// file "to" does not exits, then create one
	if (!fileSystem->Create(to, 0)) 
	{
	    printf("Append: couldn't create the file %s to append\n", to);
	    delete openFileFrom;
	    return;
	}
	openFileTo = fileSystem->Open(to);
    }

    ASSERT(openFileTo != NULL);
    // append from position "start"
    start = openFileTo->Length();
    openFileTo->Seek(start);
    
// Append the data in TransferSize chunks
    buffer = new char[TransferSize];
    openFileFrom->Seek(0);
    while ( (amountRead = openFileFrom->Read(buffer, TransferSize)) > 0) 
    {
        int result;
//	printf("start value: %d,  amountRead %d, ", start, amountRead);
//	result = openFile->WriteAt(buffer, amountRead, start);
	result = openFileTo->Write(buffer, amountRead);
//	printf("result of write: %d\n", result);
	ASSERT(result == amountRead);
//	start += amountRead;
//	ASSERT(start == openFile->Length());
    }
    delete [] buffer;

//  Write the inode back to the disk, because we have changed it
//  openFileTo->WriteBack();
//  printf("inodes have been written back\n");
    
// Close both Nachos files
    delete openFileTo;
    delete openFileFrom;
}




//----------------------------------------------------------------------
// Print
// 	Print the contents of the Nachos file "name".
//----------------------------------------------------------------------

void
Print(char *name)
{
    OpenFile *openFile;    
    int i, amountRead;
    char *buffer;

    if ((openFile = fileSystem->Open(name)) == NULL) {
	printf("Print: unable to open file %s\n", name);
	return;
    }
    
    buffer = new char[TransferSize];
    while ((amountRead = openFile->Read(buffer, TransferSize)) > 0)
	for (i = 0; i < amountRead; i++)
	    printf("%c", buffer[i]);
    delete [] buffer;

    delete openFile;		// close the Nachos file
    return;
}

//----------------------------------------------------------------------
// PerformanceTest
// 	Stress the Nachos file system by creating a large file, writing
//	it out a bit at a time, reading it back a bit at a time, and then
//	deleting the file.
//
//	Implemented as three separate routines:
//	  FileWrite -- write the file
//	  FileRead -- read the file
//	  PerformanceTest -- overall control, and print out performance #'s
//----------------------------------------------------------------------

#define FileName 	(char *)"TestFile"
#define Contents 	(char *)"1234567890"
#define ContentSize 	strlen(Contents)
#define FileSize 	((int)(ContentSize * 100))

static void 
FileWrite()
{
    OpenFile *openFile;    
    int i, numBytes;

    printf("Sequential write of %d byte file, in %d byte chunks\n", 
	FileSize, ContentSize);
    if (!fileSystem->Create(FileName, 0)) {
      printf("Perf test: can't create %s\n", FileName);
      return;
    }
    openFile = fileSystem->Open(FileName);
    if (openFile == NULL) {
	printf("Perf test: unable to open %s\n", FileName);
	return;
    }
    for (i = 0; i < FileSize; i += ContentSize) {
        numBytes = openFile->Write(Contents, ContentSize);
	if (numBytes < 10) {
	    printf("Perf test: unable to write %s\n", FileName);
	    delete openFile;
	    return;
	}
    }

//  Write the inode back to the disk, because we have changed it
//  openFile->WriteBack();
//  printf("inodes have been written back\n");
    
    delete openFile;	// close file
}

static void 
FileRead()
{
    OpenFile *openFile;    
    char *buffer = new char[ContentSize];
    int i, numBytes;

    printf("Sequential read of %d byte file, in %d byte chunks\n", 
	FileSize, ContentSize);

    if ((openFile = fileSystem->Open(FileName)) == NULL) {
	printf("Perf test: unable to open file %s\n", FileName);
	delete [] buffer;
	return;
    }
    for (i = 0; i < FileSize; i += ContentSize) {
        numBytes = openFile->Read(buffer, ContentSize);
	if ((numBytes < 10) || strncmp(buffer, Contents, ContentSize)) {
	    printf("Perf test: unable to read %s\n", FileName);
	    delete openFile;
	    delete [] buffer;
	    return;
	}
    }
    delete [] buffer;
    delete openFile;	// close file
}

void
PerformanceTest()
{
    printf("Starting file system performance test:\n");
    stats->Print();
    FileWrite();
    FileRead();
    if (!fileSystem->Remove(FileName)) {
      printf("Perf test: unable to remove %s\n", FileName);
      return;
    }
    stats->Print();
}


// 显示Nachos磁盘信息
void DiskInfo() {
    const int FreeMapSector = 0;
    const int DirectorySector = 1;

    // 总盘大小
    int totalSectors = NumSectors;
    int totalBytes = totalSectors * SectorSize;

    // --------- 读取并解析 free-map 文件内容，统计已分配扇区数 ----------
    FileHeader freeMapHdr;
    freeMapHdr.FetchFrom(FreeMapSector);
    int mapBytes = freeMapHdr.FileLength();
    if (mapBytes <= 0) {
        printf("DiskInfo: cannot read free map or free map size == 0\n");
        return;
    }
    int mapSectors = divRoundUp(mapBytes, SectorSize);
    char *mapBuf = new char[mapBytes];
    char sectorBuf[SectorSize];

    // 将 free-map 文件的所有扇区拼成连续的字节数组
    for (int i = 0; i < mapSectors; i++) {
        int sec = freeMapHdr.ByteToSector(i * SectorSize);
        synchDisk->ReadSector(sec, sectorBuf);
        int toCopy = ((i+1)*SectorSize <= mapBytes) ? SectorSize : (mapBytes - i*SectorSize);
        memcpy(mapBuf + i*SectorSize, sectorBuf, toCopy);
    }

    // 按位统计已分配扇区数（假定位图中 1 表示占用，bit 0 对应第 0 扇区）
    int usedSectors = 0;
    for (int s = 0; s < totalSectors; s++) {
        int byteIndex = s / 8;
        int bitIndex = s % 8;
        if (byteIndex >= mapBytes) break;
        unsigned char b = (unsigned char)mapBuf[byteIndex];
        if (b & (1 << bitIndex)) usedSectors++;
    }
    delete [] mapBuf;

    int usedBytes = usedSectors * SectorSize;
    int freeBytes = totalBytes - usedBytes;

    // --------- 读取目录文件，遍历目录项并统计普通文件相关数据 ----------
    FileHeader dirHdr;
    dirHdr.FetchFrom(DirectorySector);
    int dirBytes = dirHdr.FileLength();
    int dirSectors = divRoundUp(dirBytes, SectorSize);
    if (dirBytes < 0) dirBytes = 0;
    char *dirBuf = NULL;
    if (dirBytes > 0) {
        dirBuf = new char[dirBytes];
        for (int i = 0; i < dirSectors; i++) {
            int sec = dirHdr.ByteToSector(i * SectorSize);
            synchDisk->ReadSector(sec, sectorBuf);
            int toCopy = ((i+1)*SectorSize <= dirBytes) ? SectorSize : (dirBytes - i*SectorSize);
            memcpy(dirBuf + i*SectorSize, sectorBuf, toCopy);
        }
    }

    int entrySize = sizeof(DirectoryEntry);
    int entryCount = (dirBytes > 0) ? (dirBytes / entrySize) : 0;

    int fileCount = 0;
    long long totalFileBytes = 0;              // 普通文件内容的总字节数（不含头）
    long long totalOccupiedDataBytes = 0;      // 普通文件数据扇区占用的空间（含内碎片，不含文件头）
    long long totalInternalFrag = 0;           // 内碎片总字节数（仅计普通文件数据扇区）

    for (int i = 0; i < entryCount; i++) {
        DirectoryEntry *de = (DirectoryEntry*)(dirBuf + i * entrySize);
        if (de->inUse) {
            fileCount++;
            FileHeader fh;
            fh.FetchFrom(de->sector);
            int bytes = fh.FileLength();
            int dataSectors = divRoundUp(bytes, SectorSize);
            int subSectorNum = (dataSectors - 2) / (SECTOR_LIST_NUM - 1);
            long long occupied = (long long)dataSectors * SectorSize;
            long long frag = occupied - (long long)bytes;

            totalFileBytes += bytes + (subSectorNum + 1) * SectorSize;
            totalOccupiedDataBytes += occupied;
            totalInternalFrag += frag;
        }
    }
    if (dirBuf) delete [] dirBuf;

    // --------- 输出统计信息 ----------
    printf("========================= 磁盘信息 =========================\n");
    printf("总磁盘空间: %d bytes (%d sectors)\n", totalBytes, totalSectors);
    printf("已使用空间: %d bytes (%d sectors)\n", usedBytes, usedSectors);
    printf("未使用空间: %d bytes (%d sectors)\n", freeBytes, totalSectors - usedSectors);
    printf("文件数目: %d\n", fileCount);
    printf("文件总大小: %lld bytes\n", (long long)totalFileBytes);
    printf("文件内容字节数: %lld bytes\n", (long long)totalOccupiedDataBytes);
    printf("磁盘碎片字节数: %lld bytes\n", (long long)totalInternalFrag);
    printf("============================================================\n");

}

