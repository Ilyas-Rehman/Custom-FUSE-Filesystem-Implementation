## Student Information
- Name: Ilyas Rehman
- Email: VI60131@umbc.edu
- Student ID: VI60131
- Class Section: 05-LEC (1412)

## Project Description
This project implements a custom single-level filesystem using FUSE (Filesystem in Userspace). The filesystem supports 256 fixed-size files with XOR-based encoding for both filenames and data. The implementation includes:

- **Superblock management**: Maintains main and backup superblocks with filesystem metadata (signature, version, file count, magic value)
- **XOR encoding/decoding**: All filenames and file data are XOR-encoded using a randomly generated magic value to prevent plain-text storage
- **File operations**: Full support for creating, reading, writing (both append and overwrite), and deleting files
- **Persistence**: Changes are immediately written back to the filesystem image, ensuring data survives across mount/unmount cycles
- **Network byte order handling**: Proper use of htons/ntohs for endianness conversion to ensure cross-platform compatibility

The filesystem layout consists of a main superblock (22 bytes), 256 file entries (1061 bytes each), and a backup superblock (22 bytes), totaling 271,660 bytes.

## How to Compile Your Project 
1. Navigate to your project directory:
```bash
   cd /usr/src/project-5/project5-fa25-
```
2. Build the filesystem image generator:
```bash
   make build_img
```
3. Generate a fresh filesystem image:
```bash
   ./generate_fs
```
4. Compile the FUSE driver:
```bash
   make driver
```
5. (Optional) Compile the parser to inspect the filesystem:
```bash
   make parser
```
6. Create a mount point if it doesn't exist:
```bash
   mkdir -p ./mnt
```


## Sample Run of the Project, Demonstrate how to use it.
```bash
ilyas-rehman@VI60131:~/project-5$ make build_img
gcc -g -Wall -Wextra -pedantic -Werror -std=gnu11 generate-simplefs.c -o generate_fs
ilyas-rehman@VI60131:~/project-5$ ./generate_fs
Generated Magic: 60

ilyas-rehman@VI60131:~/project-5$ make run_parser
****** simplefs.img information ******
|-> Main Superblock
|-|-> .signature => single-level-fs
|-|-> .version => 1
|-|-> .num_files => 0
|-|-> .magic => 60

ilyas-rehman@VI60131:~/project-5$ ./simplefs_main simplefs.img -f ./mnt &
[1] 12345
fs loaded
magic: 60
files: 0
mounted

ilyas-rehman@VI60131:~/project-5$ echo "Hello, filesystem!" > ./mnt/test.txt

ilyas-rehman@VI60131:~/project-5$ ls -la ./mnt
total 4
drwxr-xr-x 2 root         root            0 Dec 31  1969 .
drwxr-xr-x 4 ilyas-rehman ilyas-rehman 4096 Dec  9 19:00 ..
-rw-r--r-- 1 ilyas-rehman ilyas-rehman   19 Dec  9 00:00 test.txt

ilyas-rehman@VI60131:~/project-5$ cat ./mnt/test.txt
Hello, filesystem!

ilyas-rehman@VI60131:~/project-5$ echo "More data" >> ./mnt/test.txt
ilyas-rehman@VI60131:~/project-5$ cat ./mnt/test.txt
Hello, filesystem!
More data

ilyas-rehman@VI60131:~/project-5$ echo "Created via write" > ./mnt/newfile.txt
ilyas-rehman@VI60131:~/project-5$ ls ./mnt
newfile.txt  test.txt

ilyas-rehman@VI60131:~/project-5$ stat ./mnt/test.txt
  File: ./mnt/test.txt
  Size: 29        	Blocks: 0          IO Block: 4096   regular file
Device: 35h/53d	Inode: 1           Links: 1
Access: (0644/-rw-r--r--)  Uid: ( 1000/ilyas-rehman)   Gid: ( 1000/ilyas-rehman)

ilyas-rehman@VI60131:~/project-5$ rm ./mnt/newfile.txt
ilyas-rehman@VI60131:~/project-5$ ls ./mnt
test.txt

ilyas-rehman@VI60131:~/project-5$ fusermount -u ./mnt

ilyas-rehman@VI60131:~/project-5$ make run_parser
****** simplefs.img information ******
|-> Main Superblock
|-|-> .signature => single-level-fs
|-|-> .version => 1
|-|-> .num_files => 1
|-|-> .magic => 60

|-> File Overview
|-|-> Found file 0 inuse.
|-|-|-> .data_bytes: 29
|-|-|-> .date_created: 2024-12-9
|-|-|-> .uid: 1000
|-|-|-> .gid: 1000

ilyas-rehman@VI60131:~/project-5$ strings simplefs.img | grep -i "test.txt"

ilyas-rehman@VI60131:~/project-5$ strings simplefs.img | grep -i "Hello"

ilyas-rehman@VI60131:~/project-5$ ./simplefs_main simplefs.img -f ./mnt &
fs loaded
magic: 60
files: 1
mounted

ilyas-rehman@VI60131:~/project-5$ cat ./mnt/test.txt
Hello, filesystem!
More data

ilyas-rehman@VI60131:~/project-5$ fusermount -u ./mnt
```

## LLM/AI Prompts Used
1. how do I implement XOR encoding for file data in C? - used to understand the basic XOR operation and how to apply it byte-by-byte to buffers. Helped implement the `xor()` function.

2. explain htons and ntohs in network programming - used to understand network byte order conversion and why it's necessary for cross-platform compatibility when storing integers on disk.

3. how to properly handle file operations in FUSE filesystem - used to understand the flow between different FUSE operations (getattr, readdir, read, write, create) and how they interact.

4. what does fs_create need to do when creating a new file - used to understand proper file initialization including setting UID/GID, timestamps, and encoding the filename.

5. how to implement append vs overwrite in a filesystem write- used to understand the O_APPEND flag and how to differentiate between append and overwrite modes when writing to files.

6. how to properly sync superblocks in a filesystem - used to understand why backup superblocks exist and how to keep them synchronized with the main superblock.

7. best practices for error handling in filesystem operations - used to understand which error codes (ENOENT, ENAMETOOLONG, EEXIST, EFBIG) to return in different failure scenarios.

## Sources Used
1. https://github.com/libfuse/libfuse/blob/master/example/hello.c
2. ch14.pdf
3. ch15.pdf
4. https://libfuse.github.io/doxygen/
5. https://www.gnu.org/software/libc/manual/html_node/File-Position-Primitive.html
6. https://man7.org/linux/man-pages/man2/open.2.html
