#include "proj5structs.h"
#include <errno.h>      // error codes
#include <sys/stat.h>   // stat struct for file info

// filesystem stuff
static simfs_superblock_t sb;
static simfs_superblock_t bsb;
static simfs_file_t fs[256];
static uint16_t magic;
static char* img = NULL;
static int img_fd = -1;

// xor stuff for encoding/decoding
static void xor(char* buf, size_t len, uint16_t m) {
  size_t i;
  
  for (i = 0; i < len; i++) {
    buf[i] ^= (uint8_t)m;
  }
}

// load the fs image into memory
static int load_fs(const char* path) {
  int fd;
  int i;
  
  fd = open(path, O_RDWR);
  
  if (fd < 0) {
    printf("cant open image: %s\n", path);
    return -1;
  }

  // main sb
  if (read(fd, &sb, sizeof(simfs_superblock_t)) != sizeof(simfs_superblock_t)) {
    printf("failed reading main sb\n");
    close(fd);
    return -1;
  }

  // all files
  for (i = 0; i < 256; i++) {
    if (read(fd, &fs[i], sizeof(simfs_file_t)) != sizeof(simfs_file_t)) {
      printf("failed reading file %d\n", i);
      close(fd);
      return -1;
    }
  }

  // backup sb
  if (read(fd, &bsb, sizeof(simfs_superblock_t)) != sizeof(simfs_superblock_t)) {
    printf("failed reading backup sb\n");
    close(fd);
    return -1;
  }

  img_fd = fd;

  // check if main sb is valid, if not use backup
  if (strcmp((char*)sb.signature, "single-level-fs") != 0) {
    printf("main sb bad, using backup\n");
    memcpy(&sb, &bsb, sizeof(simfs_superblock_t));
  }

  // ntohs converts from network byte order to host
  // we need this because the generator uses htons to store values
  magic = ntohs(sb.magic);
  
  printf("fs loaded\n");
  printf("magic: %d\n", magic);
  printf("files: %d\n", ntohs(sb.num_files));

  return 0;
}

// called when fs mounts
static void* fs_init(struct fuse_conn_info* conn, struct fuse_config* cfg) {
  (void) conn;
  cfg->kernel_cache = 0;
  printf("mounted\n");
  return NULL;
}

// always return 0
static int fs_open(const char* path, struct fuse_file_info* fi) {
  (void) path;
  (void) fi;
  return 0;
}

// get file attrs. needed for ls, stat, cat, etc
static int fs_getattr(const char* path, struct stat* stbuf, struct fuse_file_info* fi) {
  const char* fname;
  int res;
  int found;
  int i;
  char dname[24];
  struct tm t;
  
  (void) fi;
  res = 0;

  memset(stbuf, 0, sizeof(struct stat));

  if (strcmp(path, "/") == 0) {
    stbuf->st_mode = S_IFDIR | 0755;
    stbuf->st_nlink = 2;
  } 
  else {
    fname = path + 1;
    found = 0;

    for (i = 0; i < 256; i++) {
      if (fs[i].inuse == 1) {
        memcpy(dname, fs[i].name, 24);
        xor(dname, 24, magic);

        if (strcmp(dname, fname) == 0) {
          stbuf->st_mode = S_IFREG | 0644;
          stbuf->st_nlink = 1;
          stbuf->st_size = ntohs(fs[i].data_bytes);
          stbuf->st_uid = ntohs(fs[i].uid);
          stbuf->st_gid = ntohs(fs[i].gid);

          memset(&t, 0, sizeof(struct tm));
          t.tm_year = ntohs(fs[i].date_created[0]) - 1900;
          t.tm_mon = ntohs(fs[i].date_created[1]) - 1;
          t.tm_mday = ntohs(fs[i].date_created[2]);
          stbuf->st_mtime = mktime(&t);
          stbuf->st_atime = stbuf->st_mtime;
          stbuf->st_ctime = stbuf->st_mtime;

          found = 1;
          break;
        }
      }
    }

    if (!found) {
      res = -ENOENT;
    }
  }

  return res;
}

// list files in dir. filler is a callback that adds entries to the dir listing
static int fs_readdir(const char* path, void* buf, fuse_fill_dir_t filler, off_t offset, struct fuse_file_info* fi, enum fuse_readdir_flags flags) {
  int i;
  char dname[25];
  
  (void) offset;
  (void) fi;
  (void) flags;

  if (strcmp(path, "/") != 0) {
    return -ENOENT;
  }

  filler(buf, ".", NULL, 0, 0);
  filler(buf, "..", NULL, 0, 0);

  for (i = 0; i < 256; i++) {
    if (fs[i].inuse == 1) {
      memset(dname, 0, 25);
      memcpy(dname, fs[i].name, 24);
      xor(dname, 24, magic);

      filler(buf, dname, NULL, 0, 0);
    }
  }

  return 0;
}

// read file contents
static int fs_read(const char* path, char* buf, size_t size, off_t offset, struct fuse_file_info* fi) {
  const char* fname;
  int i;
  char dname[24];
  ssize_t fsize;
  char ddata[1024];
  
  (void) fi;
  fname = path + 1;

  for (i = 0; i < 256; i++) {
    if (fs[i].inuse == 1) {
      memcpy(dname, fs[i].name, 24);
      xor(dname, 24, magic);

      if (strcmp(dname, fname) == 0) {
        fsize = ntohs(fs[i].data_bytes);

        if (offset < fsize) {
          if (offset + (ssize_t)size > fsize) {  // cast size here
            size = fsize - offset;
          }

          memcpy(ddata, fs[i].data, 1024);
          xor(ddata, fsize, magic);

          memcpy(buf, ddata + offset, size);
        } 
        else {
          size = 0;
        }

        return size;
      }
    }
  }

  return -ENOENT;
}

// write fs changes back to image
static int write_fs(void) {
  int i;
  
  // rewind to start of file
  if (lseek(img_fd, 0, SEEK_SET) < 0) {
    printf("failed to seek\n");
    return -1;
  }

  // write main sb
  if (write(img_fd, &sb, sizeof(simfs_superblock_t)) != sizeof(simfs_superblock_t)) {
    printf("failed writing main sb\n");
    return -1;
  }

  // write all files
  for (i = 0; i < 256; i++) {
    if (write(img_fd, &fs[i], sizeof(simfs_file_t)) != sizeof(simfs_file_t)) {
      printf("failed writing file %d\n", i);
      return -1;
    }
  }

  // write backup sb
  if (write(img_fd, &bsb, sizeof(simfs_superblock_t)) != sizeof(simfs_superblock_t)) {
    printf("failed writing backup sb\n");
    return -1;
  }

  return 0;
}

// create a new file
static int fs_create(const char* path, mode_t mode, struct fuse_file_info* fi) {
  const char* fname;
  int i;
  int slot;
  char dname[24];
  time_t now;
  struct tm* t;
  char ename[24];
  
  (void) mode;
  (void) fi;
  
  fname = path + 1;
  
  // check name length
  if (strlen(fname) > 24) {
    return -ENAMETOOLONG;
  }
  
  // check if file already exists
  for (i = 0; i < 256; i++) {
    if (fs[i].inuse == 1) {
      memcpy(dname, fs[i].name, 24);
      xor(dname, 24, magic);
      
      if (strcmp(dname, fname) == 0) {
        return -EEXIST;
      }
    }
  }
  
  // find empty slot
  slot = -1;
  for (i = 0; i < 256; i++) {
    if (fs[i].inuse == 0) {
      slot = i;
      break;
    }
  }
  
  if (slot == -1) {
    return -ENOSPC;
  }
  
  // encode filename
  memset(ename, 0, 24);
  strncpy(ename, fname, 24);
  xor(ename, 24, magic);
  memcpy(fs[slot].name, ename, 24);
  
  // set file info
  fs[slot].inuse = 1;
  fs[slot].uid = htons(getuid());
  fs[slot].gid = htons(getgid());
  fs[slot].data_bytes = htons(0);
  
  // set date
  now = time(NULL);
  t = localtime(&now);
  fs[slot].date_created[0] = htons(t->tm_year + 1900);
  fs[slot].date_created[1] = htons(t->tm_mon + 1);
  fs[slot].date_created[2] = htons(t->tm_mday);
  
  // clear data
  memset(fs[slot].data, 0, 1024);
  
  // update sb
  sb.num_files = htons(ntohs(sb.num_files) + 1);
  memcpy(&bsb, &sb, sizeof(simfs_superblock_t));
  
  // write back
  write_fs();
  
  return 0;
}

// write data to file
static int fs_write(const char* path, const char* buf, size_t size, off_t offset, struct fuse_file_info* fi) {
  const char* fname;
  int i;
  char dname[24];
  size_t new_size;
  char edata[1024];
  size_t curr_size;
  int found;
  
  fname = path + 1;
  found = 0;
  
  // find file
  for (i = 0; i < 256; i++) {
    if (fs[i].inuse == 1) {
      memcpy(dname, fs[i].name, 24);
      xor(dname, 24, magic);
      
      if (strcmp(dname, fname) == 0) {
        found = 1;
        break;
      }
    }
  }
  
  // file DNE, create one
  if (!found) {
    int create_result = fs_create(path, 0644, fi);
    if (create_result < 0) {
      return create_result;
    }
    
    // now find the newly created file
    for (i = 0; i < 256; i++) {
      if (fs[i].inuse == 1) {
        memcpy(dname, fs[i].name, 24);
        xor(dname, 24, magic);
        
        if (strcmp(dname, fname) == 0) {
          found = 1;
          break;
        }
      }
    }
    
    if (!found) {
      return -ENOENT;
    }
  }
  
  // now we have a valid file at index i
  curr_size = ntohs(fs[i].data_bytes);
  
  // check for append flag
  if (fi->flags & O_APPEND) {
    offset = curr_size;
  }
  
  // check if write would exceed max size
  if (offset + size > 1024) {
    return -EFBIG;
  }
  
  // decode existing data if any
  memcpy(edata, fs[i].data, 1024);
  if (curr_size > 0) {
    xor(edata, curr_size, magic);
  }
  
  // write new data
  memcpy(edata + offset, buf, size);
  
  // calc new size
  new_size = offset + size;
  if (new_size < curr_size) {
    new_size = curr_size;
  }
  
  // clear any data beyond new_size before encoding
  if (new_size < 1024) {
  memset(edata + new_size, 0, 1024 - new_size);
  }
  
  // encode data
  xor(edata, new_size, magic);
  memcpy(fs[i].data, edata, 1024);
  
  // update size
  fs[i].data_bytes = htons(new_size);
  
  // write back
  write_fs();
  
  return size;
}

// delete a file
static int fs_unlink(const char* path) {
  const char* fname;
  int i;
  char dname[24];
  
  fname = path + 1;
  
  // find file
  for (i = 0; i < 256; i++) {
    if (fs[i].inuse == 1) {
      memcpy(dname, fs[i].name, 24);
      xor(dname, 24, magic);
      
      if (strcmp(dname, fname) == 0) {
        
        // mark as not in use
        fs[i].inuse = 0;
        fs[i].data_bytes = htons(0);
        
        // update sb
        sb.num_files = htons(ntohs(sb.num_files) - 1);
        memcpy(&bsb, &sb, sizeof(simfs_superblock_t));
        
        // write back
        write_fs();
        
        return 0;
      }
    }
  }
  
  return -ENOENT;
}

// TODO: fill out each of these!
static struct fuse_operations simfs_operations = {
  .init       = fs_init,
  .getattr    = fs_getattr,
  .readdir    = fs_readdir,
  .read       = fs_read,
  .open       = fs_open,
  .create     = fs_create,
  .write      = fs_write,
  .unlink     = fs_unlink
};

/**
 *  SimpleFS Main Loop. Objectives:
 *    1. load the file via the first argument passed to this program.
 *    2. store it somewhere in your program.
 *    3. fuse_main() will tell FUSE to start and readies your directory.
 *    4. this should return 1 if the filesystem image does not exist.
 *
 *  Syntax:
 *    simplefs_main <your_fs.img> <fuse_flags> <mount_point>
 *
 *  Where:
 *    - <your_fs.img> is the generated filesystem image you made.
 *    - <fuse_flags> are flags that FUSE recognizes. some may be -f for "foreground", and -d for "debug"
 *    - <mount_point> is a directory on your machine.
 * */
int main(int argc, char* argv[]) {
  if (argc < 2) {
    printf("usage: %s <fs_img> [fuse_opts] <mount_pt>\n", argv[0]);
    return 1;
  }

  img = argv[1];

  if (load_fs(img) != 0) {
    printf("failed to load fs\n");
    return 1;
  }

  // knowing that the first argument isnt valid we skip over it.
  return fuse_main(--argc, ++argv, &simfs_operations, NULL);
}
