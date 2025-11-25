#include "klib.h"
#include "file.h"
#include "proc.h"
#include "vme.h"
#include "fs.h"

#define TOTAL_FILE 128

file_t files[TOTAL_FILE];

#define TOTAL_PIPE 32

static pipe_t pipes[TOTAL_PIPE];

static file_t *falloc() {
  // Lab3-1: find a file whose ref==0, init it, inc ref and return it, return NULL if none
  // TODO();
  for (int i = 0; i < TOTAL_FILE; i++) {
    if (files[i].ref == 0) {
      files[i].ref++;
      files[i].type = TYPE_NONE;
      return &files[i];
    }
  }
  return NULL;
}

static pipe_t *pipe_alloc(){
    for(int i = 0; i < TOTAL_PIPE; i++){
        if(pipes[i].read_open == 0 && pipes[i].write_open == 0){
            return &pipes[i];
        }
    }
    return NULL;
}

void pipe_init(pipe_t *pipe){
  pipe->read_pos = 0;
  pipe->write_pos = 0;
  pipe->read_open = 1;
  pipe->write_open = 1;
  pipe->empty = PIPE_SIZE;
  pipe->full = 0;
  sem_init(&pipe->mutex, 1);
  sem_init(&pipe->cv_buf, 0);
  pipe->no = 0;
}

file_t *fopen(const char *path, int mode, int depth) {
  if (depth > 35) return NULL;
  file_t *fp = falloc();
  inode_t *ip = NULL;
  if (!fp) goto bad;
  // TODO: Lab3-2, determine type according to mode
  // iopen in Lab3-2: if file exist, open and return it
  //       if file not exist and type==TYPE_NONE, return NULL
  //       if file not exist and type!=TYPE_NONE, create the file as type
  // you can ignore this in Lab3-1
  int open_type = 114514;
  if(mode & O_CREATE) {
    if(mode & O_DIR) {
      open_type = TYPE_DIR;
    } else {
      open_type = TYPE_FILE;
    }
  } else {
    open_type = TYPE_NONE;
  }
  ip = iopen(path, open_type);
  if (!ip) goto bad;
  int type = itype(ip);
  if (type == TYPE_SYMLINK) {
    // Lab3-2: handle symlink
    // read the target path from symlink file
    char target_path[MAX_NAME + 1];
    int ret = iread(ip, 0, target_path, MAX_NAME + 1);
    iclose(ip);
    ip = NULL; // prevent double close in bad
    
    if (ret != MAX_NAME + 1) goto bad;
    
    // release the current file_t and recursively open the target
    fclose(fp);
    return fopen(target_path, mode, depth + 1);
  } else if (type == TYPE_FILE || type == TYPE_DIR) {
    // TODO: Lab3-2, if type is not DIR, go bad if mode&O_DIR
    if (type != TYPE_DIR && (mode & O_DIR)) goto bad;
    // TODO: Lab3-2, if type is DIR, go bad if mode WRITE or TRUNC
    if (type == TYPE_DIR && (mode & (O_WRONLY | O_TRUNC))) goto bad;
    // TODO: Lab3-2, if mode&O_TRUNC, trunc the file
    if (mode & O_TRUNC) {
      itrunc(ip);
    }
    fp->type = TYPE_FILE; // file_t don't and needn't distingush between file and dir
    fp->inode = ip;
    fp->offset = 0;
  } else if (type == TYPE_DEV) {
    fp->type = TYPE_DEV;
    fp->dev_op = dev_get(idevid(ip));
    iclose(ip);
    ip = NULL;
  } else if (type == TYPE_FIFO) {
    // 处理 FIFO 文件
    int fifo_addr = ififoaddr(ip);
    pipe_t *pipe = (pipe_t *)fifo_addr;
    
    // 检查 pipe 是否有效,如果无效或 inode 不匹配则重新分配
    if (!pipe || pipe->no != ino(ip)) {
      pipe = pipe_alloc();
      if (!pipe) goto bad;
      pipe_init(pipe);
      pipe->no = ino(ip);
      isetfifo(ip, pipe);
    }
    
    fp->type = TYPE_PIPE;
    fp->pipe = pipe;
    fp->inode = ip;
    fp->readable = !(mode & O_WRONLY);
    fp->writable = (mode & O_WRONLY) || (mode & O_RDWR);
    fp->offset = 0;
  } else assert(0);
  fp->readable = !(mode & O_WRONLY);
  fp->writable = (mode & O_WRONLY) || (mode & O_RDWR);
  return fp;
bad:
  if (fp) fclose(fp);
  if (ip) iclose(ip);
  return NULL;
}

int fread(file_t *file, void *buf, uint32_t size) {
  // Lab3-1, distribute read operation by file's type
  // remember to add offset if type is FILE (check if iread return value >= 0!)
  if (!file->readable) return -1;
  
  // WEEK6: check write permission for copy-on-write
  // 在写入buf之前，检查[buf, buf+size]的读写权限
  for (uint32_t addr = PAGE_DOWN(buf); addr < PAGE_UP((uint32_t)buf + size); addr += PGSIZE) {
    PTE *pte = vm_walkpte(vm_curr(), addr, 0);
    if (pte && pte->present && !pte->read_write) {
      // 如果页面存在但不可写，触发页错误处理以执行写时拷贝
      vm_pgfault(addr, PTE_W);
    }
  }
  
  if (file->type == TYPE_FILE) {
    int n = iread(file->inode, file->offset, buf, size);
    if (n != -1) file->offset += n;
    return n;
  } else if (file->type == TYPE_DEV) {
    return file->dev_op->read(buf, size);
  } else if (file->type == TYPE_PIPE) {
    return pipe_read(file, buf, size);
  }
  return -1;
}

int fwrite(file_t *file, const void *buf, uint32_t size) {
  // Lab3-1, distribute write operation by file's type
  // remember to add offset if type is FILE (check if iwrite return value >= 0!)
  if (!file->writable) return -1;
  // TODO();
  if (file->type == TYPE_FILE) {
    int n = iwrite(file->inode, file->offset, buf, size);
    if (n != -1) file->offset += n;
    return n;
  } else if (file->type == TYPE_DEV) {
    return file->dev_op->write(buf, size);
  } else if (file->type == TYPE_PIPE) {
    return pipe_write(file, buf, size);
  }
  return -1;
}

uint32_t fseek(file_t *file, uint32_t off, int whence) {
  // Lab3-1, change file's offset, do not let it cross file's size
  if (file->type == TYPE_FILE) {
    // TODO();
    uint32_t newoff;
    if (whence == SEEK_SET) {
      newoff = off;
    } else if (whence == SEEK_CUR) {
      newoff = file->offset + off;
    } else if (whence == SEEK_END) {
      newoff = isize(file->inode) + off;
    } else {
      return -1;
    }
    if (newoff > isize(file->inode)) {
      newoff = isize(file->inode);
    }
    file->offset = newoff;
    return newoff;
  }
  return -1;
}

file_t *fdup(file_t *file) {
  // Lab3-1, inc file's ref, then return itself
  // TODO();
  file->ref++;
  return file;
}

void fclose(file_t *file) {
  // Lab3-1, dec file's ref, if ref==0 and it's a file, call iclose
  // TODO();
  file->ref--;
  if (file->ref == 0) {
    if (file->type == TYPE_FILE) {
      iclose(file->inode);
    } else if (file->type == TYPE_PIPE) {
      // 检查是否是 FIFO
      if (file->inode != NULL) {
        // 这是 FIFO,按照普通文件方式关闭
        iclose(file->inode);
      } else {
        // 这是普通 pipe,关闭管道两端
        pipe_t *pipe = file->pipe;
        sem_p(&pipe->mutex);
        if (file->readable) {
          pipe->read_open = 0;
        }
        if (file->writable) {
          pipe->write_open = 0;
        }
        // 唤醒所有等待在管道上的进程
        while (!list_empty(&pipe->cv_buf.wait_list)) {
          sem_v(&pipe->cv_buf);
        }
        sem_v(&pipe->mutex);
      }
    }
  }
}

int flink(const char *oldpath, const char *newpath) {
  inode_t *old_ip = iopen(oldpath, TYPE_NONE);
  if (!old_ip) return -1;
  if (itype(old_ip) == TYPE_DIR) {
    iclose(old_ip);
    return -1;
  }
  inode_t *new_ip = ilink(newpath, old_ip);
  if (!new_ip) {
    iclose(old_ip);
    return -1;
  }
  iclose(new_ip);
  iclose(old_ip);
  return 0;
}

int fsymlink(const char *oldpath, const char *newpath) {
  // check if newpath already exists
  inode_t *ip = iopen(newpath, TYPE_NONE);
  if (ip) {
    iclose(ip);
    return -1;
  }
  
  // create new symlink file
  ip = iopen(newpath, TYPE_SYMLINK);
  if (!ip) return -1;
  
  // write oldpath to the file
  // ensure buffer is zero-initialized and size is MAX_NAME + 1
  char buf[MAX_NAME + 1];
  memset(buf, 0, sizeof(buf));
  strncpy(buf, oldpath, MAX_NAME);
  
  int ret = iwrite(ip, 0, buf, MAX_NAME + 1);
  iclose(ip);
  
  return (ret == MAX_NAME + 1) ? 0 : -1;
}

int pipe_open(file_t *pipe_files[2]) {
  // TODO: WEEK11-link-pipe
  pipe_t *pipe = pipe_alloc();
  if(!pipe) return -1;

  // alloc read_side and write_side
  file_t *read_side = falloc();
  file_t *write_side = falloc();
  if (!read_side || !write_side) {
      if (read_side) fclose(read_side);
      if (write_side) fclose(write_side);
      return -1;
  }
  assert(read_side && write_side);

  // 设置文件结构
  read_side->type = TYPE_PIPE;
  read_side->pipe = pipe;
  read_side->inode = NULL;
  read_side->dev_op = NULL;
  read_side->readable = 1;
  read_side->writable = 0;
  read_side->offset = 0;
  read_side->ref = 1;

  write_side->type = TYPE_PIPE;
  write_side->pipe = pipe;
  write_side->inode = NULL;
  write_side->dev_op = NULL;
  write_side->readable = 0;
  write_side->writable = 1;
  write_side->offset = 0;
  write_side->ref = 1;

  // 初始化管道结构
  pipe_init(pipe);

  pipe_files[0] = read_side;
  pipe_files[1] = write_side;

  assert(pipe_files[0] && pipe_files[1]);

  return 0;
}

int pipe_read(file_t *file, void *buf, uint32_t size) {
  pipe_t *pipe = file->pipe;
  sem_p(&pipe->mutex);

  if (!pipe->read_open) {
    sem_v(&pipe->mutex);
    return -1;
  }

  // If pipe is empty, wait
  while (pipe->full == 0) {
    if (!pipe->write_open) {
      sem_v(&pipe->mutex);
      return 0; // EOF
    }
    
    // Notify writers (though if empty, writers shouldn't be waiting for space, but for correctness)
    while (!list_empty(&pipe->cv_buf.wait_list)) {
        sem_v(&pipe->cv_buf);
    }

    sem_v(&pipe->mutex);
    sem_p(&pipe->cv_buf);
    sem_p(&pipe->mutex);
  }

  int read_count = 0;
  char *p = (char *)buf;
  
  // Read available data up to size
  int to_read = size;
  if (to_read > pipe->full) {
    to_read = pipe->full;
  }

  for (int i = 0; i < to_read; i++) {
    p[i] = pipe->buffer[pipe->read_pos];
    pipe->read_pos = (pipe->read_pos + 1) % PIPE_SIZE;
  }
  pipe->full -= to_read;
  pipe->empty += to_read;
  read_count = to_read;

  // Wake up writers
  while (!list_empty(&pipe->cv_buf.wait_list)) {
      sem_v(&pipe->cv_buf);
  }

  sem_v(&pipe->mutex);
  return read_count;
}

int pipe_write(file_t *file, const void *buf, uint32_t size) {
  pipe_t *pipe = file->pipe;
  sem_p(&pipe->mutex);

  if (!pipe->write_open) {
    sem_v(&pipe->mutex);
    return -1;
  }

  int written = 0;
  const char *p = (const char *)buf;

  while (written < size) {
    if (!pipe->read_open) {
      sem_v(&pipe->mutex);
      return written;
    }

    if (pipe->full == PIPE_SIZE) {
      // Buffer full, wait
      while (!list_empty(&pipe->cv_buf.wait_list)) {
          sem_v(&pipe->cv_buf);
      }
      sem_v(&pipe->mutex);
      sem_p(&pipe->cv_buf);
      sem_p(&pipe->mutex);
      continue;
    }

    pipe->buffer[pipe->write_pos] = p[written];
    pipe->write_pos = (pipe->write_pos + 1) % PIPE_SIZE;
    pipe->full++;
    pipe->empty--;
    written++;
  }

  // Wake up readers
  while (!list_empty(&pipe->cv_buf.wait_list)) {
      sem_v(&pipe->cv_buf);
  }

  sem_v(&pipe->mutex);
  return written;
}

void pipe_close(pipe_t *pipe) {
  // TODO: WEEK11-link-pipe
  assert(pipe);
  pipe->read_open = 0;
  pipe->write_open = 0;
  memset(pipe->buffer, 0, PIPE_SIZE);
}

file_t *mkfifo(const char *path, int mode){
  inode_t *ip = iopen(path, TYPE_NONE);
  if (ip) {
    iclose(ip);
    return NULL;
  }
  
  file_t *fp = falloc();
  if (!fp) return NULL;
  
  pipe_t *pipe = pipe_alloc();
  if (!pipe) {
    fp->ref = 0;
    return NULL;
  }
  
  ip = iopen(path, TYPE_FIFO);
  if (!ip) {
    fp->ref = 0;
    return NULL;
  }
  
  pipe_init(pipe);
  pipe->no = ino(ip);
  isetfifo(ip, pipe);
  
  fp->type = TYPE_PIPE;
  fp->pipe = pipe;
  fp->inode = ip;
  fp->readable = !(mode & O_WRONLY);
  fp->writable = (mode & O_WRONLY) || (mode & O_RDWR);
  fp->offset = 0;
  
  return fp;
}

void rmfifo(int no){
  for(int i = 0; i < TOTAL_PIPE; i++){
    if(pipes[i].no == no){
      pipe_close(&pipes[i]);
      pipes[i].no = 0;
      return;
    }
  }
}