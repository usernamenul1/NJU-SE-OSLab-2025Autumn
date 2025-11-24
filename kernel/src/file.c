#include "klib.h"
#include "file.h"
#include "proc.h"
#include "vme.h"
#include "fs.h"

#define TOTAL_FILE 128

file_t files[TOTAL_FILE];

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