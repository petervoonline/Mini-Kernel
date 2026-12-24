/*
     File        : file_system.C

     Author      : Riccardo Bettati
     Modified    : 2021/11/28

     Description : Implementation of simple File System class.
                   Has support for numerical file identifiers.
 */

/*--------------------------------------------------------------------------*/
/* DEFINES */
/*--------------------------------------------------------------------------*/

    /* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "assert.H"
#include "console.H"
#include "debug.H"
#include "file_system.H"
#include "utils.H"

/*--------------------------------------------------------------------------*/
/* CLASS Inode */
/*--------------------------------------------------------------------------*/

/* You may need to add a few functions, for example to help read and store 
   inodes from and to disk. */

/*--------------------------------------------------------------------------*/
/* CLASS FileSystem */
/*--------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------*/
/* CONSTRUCTOR */
/*--------------------------------------------------------------------------*/

FileSystem::FileSystem() {
    KLOG("In file system constructor.\n");
    disk = nullptr;
    size = 0;
    inodes = new Inode[MAX_INODES]; //on the heap, kernel stack is small
    free_blocks = new unsigned char[SimpleDisk::BLOCK_SIZE];
}

FileSystem::~FileSystem() {
    KLOG("unmounting file system\n");
    /* Make sure that the inode list and the free list are saved. */
    if (disk != nullptr) {
        SaveInodes();
        SaveFreeList();
    }
    delete[] inodes;
    delete[] free_blocks;
}

void FileSystem::LoadInodes() {
    unsigned char buf[SimpleDisk::BLOCK_SIZE];
    disk->read(INODES_BLOCK, buf);
    memcpy(inodes, buf, MAX_INODES * sizeof(Inode));
    for (unsigned int i = 0; i < MAX_INODES; i++) {
        inodes[i].fs = this; //pointer saved on disk is stale
    }
}

void FileSystem::SaveInodes() {
    unsigned char buf[SimpleDisk::BLOCK_SIZE];
    memset(buf, 0, SimpleDisk::BLOCK_SIZE);
    memcpy(buf, inodes, MAX_INODES * sizeof(Inode));
    disk->write(INODES_BLOCK, buf);
}

void FileSystem::LoadFreeList() {
    disk->read(FREELIST_BLOCK, free_blocks);
}

void FileSystem::SaveFreeList() {
    disk->write(FREELIST_BLOCK, free_blocks);
}

bool FileSystem::IsBlockFree(unsigned int _block_no) {
    //bit set means used
    return (free_blocks[_block_no / 8] & (1 << (_block_no % 8))) == 0;
}

void FileSystem::SetBlockUsed(unsigned int _block_no, bool _used) {
    if (_used) {
        free_blocks[_block_no / 8] |= (1 << (_block_no % 8));
    } else {
        free_blocks[_block_no / 8] &= ~(1 << (_block_no % 8));
    }
}

short FileSystem::GetFreeInode() {
    for (unsigned int i = 0; i < MAX_INODES; i++) {
        if (!inodes[i].used) {
            return i;
        }
    }
    return -1;
}

int FileSystem::GetFreeBlock() {
    for (unsigned int b = 0; b < SimpleDisk::BLOCK_SIZE * 8; b++) {
        if (IsBlockFree(b)) {
            return b;
        }
    }
    return -1;
}

/*--------------------------------------------------------------------------*/
/* FILE SYSTEM FUNCTIONS */
/*--------------------------------------------------------------------------*/


bool FileSystem::Mount(SimpleDisk * _disk) {
    KLOG("mounting file system from disk\n");
    /* Here you read the inode list and the free list into memory */
    disk = _disk;
    LoadInodes();
    LoadFreeList();

    //formatted disk always has blocks 0 and 1 marked used
    if (IsBlockFree(INODES_BLOCK) || IsBlockFree(FREELIST_BLOCK)) {
        disk = nullptr;
        return false;
    }
    return true;
}

bool FileSystem::Format(SimpleDisk * _disk, unsigned int _size) { // static!
    KLOG("formatting disk\n");
    /* Here you populate the disk with an initialized (probably empty) inode list
       and a free list. Make sure that blocks used for the inodes and for the free list
       are marked as used, otherwise they may get overwritten. */
    unsigned int num_blocks = _size / SimpleDisk::BLOCK_SIZE;
    if (num_blocks > SimpleDisk::BLOCK_SIZE * 8) { //bitmap holds one bit per block
        return false;
    }
    unsigned char buf[SimpleDisk::BLOCK_SIZE];
    //empty inode list
    memset(buf, 0, SimpleDisk::BLOCK_SIZE);
    _disk->write(INODES_BLOCK, buf);

    //mark blocks 0 and 1 used, and blocks past the file system size
    memset(buf, 0, SimpleDisk::BLOCK_SIZE);
    for (unsigned int b = 0; b < SimpleDisk::BLOCK_SIZE * 8; b++) {
        if (b == INODES_BLOCK || b == FREELIST_BLOCK || b >= num_blocks) {
            buf[b / 8] |= (1 << (b % 8));
        }
    }
    _disk->write(FREELIST_BLOCK, buf);
    return true;
}

Inode * FileSystem::LookupFile(int _file_id) {
#ifdef KERNEL_VERBOSE
    Console::puts("looking up file with id = "); Console::puti(_file_id); Console::puts("\n");
#endif
    /* Here you go through the inode list to find the file. */
    for (unsigned int i = 0; i < MAX_INODES; i++) {
        if (inodes[i].used && inodes[i].id == _file_id) {
            return &inodes[i];
        }
    }
    return nullptr;
}

bool FileSystem::CreateFile(int _file_id) {
#ifdef KERNEL_VERBOSE
    Console::puts("creating file with id:"); Console::puti(_file_id); Console::puts("\n");
#endif
    /* Here you check if the file exists already. If so, throw an error.
       Then get yourself a free inode and initialize all the data needed for the
       new file. After this function there will be a new file on disk. */
    if (LookupFile(_file_id) != nullptr) {
        return false;
    }

    short i = GetFreeInode();
    int b = GetFreeBlock();
    if (i < 0 || b < 0) { //no inode or block left
        return false;
    }
    inodes[i].id = _file_id;
    inodes[i].used = true;
    inodes[i].block_no = b;
    inodes[i].file_size = 0;
    inodes[i].fs = this;
    SetBlockUsed(b, true);

    SaveInodes();
    SaveFreeList();
    return true;
}

bool FileSystem::DeleteFile(int _file_id) {
#ifdef KERNEL_VERBOSE
    Console::puts("deleting file with id:"); Console::puti(_file_id); Console::puts("\n");
#endif
    /* First, check if the file exists. If not, throw an error. 
       Then free all blocks that belong to the file and delete/invalidate 
       (depending on your implementation of the inode list) the inode. */
    Inode * inode = LookupFile(_file_id);
    if (inode == nullptr) {
        return false;
    }
    SetBlockUsed(inode->block_no, false);
    inode->used = false;
    SaveInodes();
    SaveFreeList();
    return true;
}
