/*
 File: ContFramePool.C
 
 Author: Peter Vo
 Date  : 9/20/2026
 
 */



/*--------------------------------------------------------------------------*/
/* DEFINES */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* INCLUDES */
/*--------------------------------------------------------------------------*/

#include "cont_frame_pool.H"
#include "console.H"
#include "utils.H"
#include "assert.H"

/*--------------------------------------------------------------------------*/
/* DATA STRUCTURES */
/*--------------------------------------------------------------------------*/

ContFramePool* ContFramePool::head_pool_ptr = nullptr;

/*--------------------------------------------------------------------------*/
/* CONSTANTS */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* FORWARDS */
/*--------------------------------------------------------------------------*/

/* -- (none) -- */

/*--------------------------------------------------------------------------*/
/* METHODS FOR CLASS   C o n t F r a m e P o o l */
/*--------------------------------------------------------------------------*/

ContFramePool::FrameState ContFramePool::get_state(unsigned long _frame_no) {
    // 2 bits per frame, 4 frames per byte
    unsigned long frame_pos = _frame_no - base_frame_no;
    unsigned int shift = (frame_pos % 4) * 2; 
    unsigned char state = ((bitmap_ptr[frame_pos/4]) >> shift) & 0x3;
    return static_cast<FrameState>(state);
}

void ContFramePool::set_state(unsigned long _frame_no, FrameState _state) {
    // 2 bits per frame, 4 frames per byte
    unsigned long frame_pos = _frame_no - base_frame_no;
    unsigned long byte_pos =  frame_pos / 4;
    unsigned int shift = (frame_pos % 4) * 2; 

    bitmap_ptr[byte_pos] &= ~(0x3 << shift); // create mask and clear the state,
    bitmap_ptr[byte_pos] |= (static_cast<unsigned char>(_state) << shift); // set the state and 
}

ContFramePool::ContFramePool(unsigned long _base_frame_no,
                             unsigned long _n_frames,
                             unsigned long _info_frame_no)
{
    base_frame_no = _base_frame_no;
    nFrames = _n_frames;
    info_frame_no = _info_frame_no;
    nFreeFrames = _n_frames;

    // Building a front inserted linked list of the pools [head_pool_ptr -> process pool -> kernel pool-> null]
    next_pool_ptr = head_pool_ptr;
    head_pool_ptr = this;

    // If _info_frame_no is zero then we keep management info in the first
    //frame, else we use the provided frame to keep management info
    if(info_frame_no == 0) {
        bitmap_ptr = (unsigned char *) (base_frame_no * FRAME_SIZE);
    } else {
        bitmap_ptr = (unsigned char *) (info_frame_no * FRAME_SIZE);
    }
    
    // Everything ok. Proceed to mark all frame as free.
    for(unsigned long cur_pos = 0; cur_pos < nFrames; cur_pos++) {
        set_state(base_frame_no + cur_pos, FrameState::Free);
    }
    
    // 
    if(info_frame_no == 0) {
        set_state(base_frame_no, FrameState::HoS);
        nFreeFrames--;
    }
    
    Console::puts("Frame Pool initialized\n");
}

unsigned long ContFramePool::get_frames(unsigned int _n_frames)
{
    // return 0 if no frames to get or not enough free frames
    if (_n_frames == 0 || _n_frames > nFreeFrames) {
        return 0;
    }

    unsigned long cur_pos = 0;
    unsigned int counter = 0;
    while (cur_pos < nFrames) {
        // loop through all available frame, keep track of free frame block
        if (get_state(base_frame_no + cur_pos) == FrameState::Free) {
            counter++;
        } 
        else { // reset if find non free frame 
            counter = 0;
        }
        cur_pos++;
        // free frame block found 
        if (counter == _n_frames) {
            unsigned long head_pos = cur_pos - _n_frames;
            // Set head frame to HoS to and all contiguous frames to Used
            set_state(base_frame_no + head_pos, FrameState::HoS); 
            for(unsigned long i = 1; i < _n_frames; i++) {
                set_state(base_frame_no + head_pos + i, FrameState::Used);
            }
            nFreeFrames = nFreeFrames - _n_frames;
            return base_frame_no + head_pos;
        }
    }
    return 0;
}

void ContFramePool::mark_inaccessible(unsigned long _base_frame_no,
                                      unsigned long _n_frames)
{
    // check boundary of the frames range
    if (!((_base_frame_no >= base_frame_no) && ( _base_frame_no + _n_frames <= base_frame_no + nFrames))) {
        assert(false);
    }
    // mark head as HoS and rest of block as Used 
    set_state(_base_frame_no, FrameState::HoS);
    for(unsigned long cur_pos = 1; cur_pos < _n_frames; cur_pos++) {
        set_state(_base_frame_no + cur_pos, FrameState::Used);
    }
    nFreeFrames = nFreeFrames - _n_frames;
}

void ContFramePool::release_frames(unsigned long _first_frame_no)
{
    ContFramePool * pool_ptr = head_pool_ptr;
    // pool pointer is static so loop until correct pool is found
    while (pool_ptr != nullptr) {
        if ((pool_ptr->base_frame_no <= _first_frame_no) && (_first_frame_no < pool_ptr->base_frame_no + pool_ptr->nFrames)) {
            break;
        }
        // move to next pool
        pool_ptr = pool_ptr->next_pool_ptr;
    }
    // fail if frame does not fit into any pool
    assert(pool_ptr != nullptr);
    assert(pool_ptr->get_state(_first_frame_no) == FrameState::HoS);
    pool_ptr->set_state(_first_frame_no, FrameState::Free);
    unsigned int count = 1; // count the relaesed frames
    // free all contiguous used frames, break if not Used
    for(unsigned long cur_pos = _first_frame_no - pool_ptr->base_frame_no + 1; cur_pos < pool_ptr->nFrames; cur_pos++) {
        if (pool_ptr->get_state(pool_ptr->base_frame_no + cur_pos) == FrameState::Used) {
            pool_ptr->set_state(pool_ptr->base_frame_no + cur_pos, FrameState::Free); 
            count++;
        }
        else {
            break;
        }
    }
    pool_ptr->nFreeFrames = pool_ptr->nFreeFrames + count;
}

unsigned long ContFramePool::needed_info_frames(unsigned long _n_frames)
{
   unsigned long nNeededFrames;
   // 4 frames per byte, round up to whole frames
   nNeededFrames = _n_frames / (FRAME_SIZE * 4) + (_n_frames % (FRAME_SIZE * 4) > 0 ? 1 : 0);
   return nNeededFrames;
}
