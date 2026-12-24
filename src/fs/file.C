/*
     File        : file.C

     Author      : Riccardo Bettati
     Modified    : 2021/11/28

     Description : Implementation of simple File class, with support for
                   sequential read/write operations.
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
#include "file.H"

/*--------------------------------------------------------------------------*/
/* CONSTRUCTOR/DESTRUCTOR */
/*--------------------------------------------------------------------------*/

File::File(FileSystem *_fs, int _id) {
    KLOG("Opening file.\n");
    fs = _fs;
    inode = fs->LookupFile(_id);
    current_pos = 0;

    //copy the file block into the cache
    if (inode != nullptr) {
        fs->disk->read(inode->block_no, block_cache);
    }
}

File::~File() {
    KLOG("Closing file.\n");
    /* Make sure that you write any cached data to disk. */
    /* Also make sure that the inode in the inode list is updated. */
    if (inode != nullptr) {
        fs->disk->write(inode->block_no, block_cache);
        fs->SaveInodes(); //file size may have changed
    }
}

/*--------------------------------------------------------------------------*/
/* FILE FUNCTIONS */
/*--------------------------------------------------------------------------*/

int File::Read(unsigned int _n, char *_buf) {
    KLOG("reading from file\n");
    if (inode == nullptr) {
        return 0;
    }

    //stop at the end of the file
    unsigned int count = 0;
    while (count < _n && current_pos < inode->file_size) {
        _buf[count] = block_cache[current_pos];
        count++;
        current_pos++;
    }
    return count;
}

int File::Write(unsigned int _n, const char *_buf) {
    KLOG("writing to file\n");
    if (inode == nullptr) {
        return 0;
    }

    //stop at the max file size of one block
    unsigned int count = 0;
    while (count < _n && current_pos < SimpleDisk::BLOCK_SIZE) {
        block_cache[current_pos] = _buf[count];
        count++;
        current_pos++;
    }

    //extend the file if the write went past the end
    if (current_pos > inode->file_size) {
        inode->file_size = current_pos;
    }
    return count;
}

void File::Reset() {
    KLOG("resetting file\n");
    current_pos = 0;
}

bool File::EoF() {
    KLOG("checking for EoF\n");
    return inode == nullptr || current_pos >= inode->file_size;
}
