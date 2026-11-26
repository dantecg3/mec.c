#if defined(__linux__)
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#elif defined(__APPLE__)
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#ifndef MEC_SYS_H
#define MEC_SYS_H

#include "base.h"

#ifdef WINDOWS__
#include <windows.h>
#elif defined(LINUX__) || defined(MACOS__)
#include <time.h>
#include <unistd.h>
#include <dlfcn.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef MACOS__
#include <mach-o/dyld.h>
#endif
#else
#error "unsupported platform"
#endif

typedef void *SYS_Dir;
typedef uint8 SYS_Entry_Kind;

#define SYS_MAX_PATH_SIZE 4096
#define SYS_MAX_NAME_SIZE 260

enum
{
  SYS_ENTRY_OTHER     = 0x00,
  SYS_ENTRY_FILE      = 0x01,
  SYS_ENTRY_DIRECTORY = 0x02
};

void   *sys_alloc (usize size);
void   *sys_realloc (void *thing, usize new_size);
void    sys_free (void **p_thing);
uint64  sys_time_now (void);
void    sys_proc_path (char buffer[SYS_MAX_PATH_SIZE]);
void   *sys_load_dynlib (const char *path);
void    sys_unload_dynlib (void *handle);
void   *sys_dynlib_symbol (void *handle, const char *name);
SYS_Dir sys_dir_open (const char *path);
bool    sys_dir_next (SYS_Dir dir, char name[SYS_MAX_NAME_SIZE], SYS_Entry_Kind *kind);
void    sys_dir_close (SYS_Dir *p_dir);
uint64  sys_file_mtime (const char *path);

#ifdef MEC_IMPL
typedef struct SYS_Dir_Header
{
#ifdef WINDOWS__
  HANDLE           handle;
  WIN32_FIND_DATAA data;
  bool             pending;
#else
  DIR *handle;
#endif
} SYS_Dir_Header;

static inline bool sys_dir_is_dot (const char *name)
{
  return name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'));
}

void *sys_alloc (usize size)
{
  $assert (size != 0, "");

  void *thing = malloc (size);
  if (thing == NULL)
    $panic ("sys_alloc: failed to malloc");

  return thing;
}

void *sys_realloc (void *thing, usize new_size)
{
  $assert (thing != NULL, "");
  $assert (new_size != 0, "");

  void *new_thing = realloc (thing, new_size);
  if (new_thing == NULL && new_size > 0)
    $panic ("sys_realloc: failed to realloc");

  return new_thing;
}

void sys_free (void **p_thing)
{
  $assert (p_thing != NULL, "");

  if (*p_thing == NULL)
    return;

  free (*p_thing);
  *p_thing = NULL;
}

uint64 sys_time_now (void)
{
#ifdef WINDOWS__
  LARGE_INTEGER frequency;
  LARGE_INTEGER counter;
  QueryPerformanceFrequency (&frequency);
  QueryPerformanceCounter (&counter);
  return (uint64)(counter.QuadPart * 1000000000ull / frequency.QuadPart);
#else
  struct timespec ts;
  clock_gettime (CLOCK_MONOTONIC, &ts);
  return (uint64)ts.tv_sec * 1000000000ull + (uint64)ts.tv_nsec;
#endif
}

void sys_proc_path (char buffer[SYS_MAX_PATH_SIZE])
{
#ifdef WINDOWS__
  DWORD length = GetModuleFileNameA (NULL, buffer, SYS_MAX_PATH_SIZE);
  if (length == 0 || length >= SYS_MAX_PATH_SIZE)
    buffer[0] = '\0';
#elif defined(LINUX__)
  ssize_t length = readlink ("/proc/self/exe", buffer, SYS_MAX_PATH_SIZE - 1);
  if (length == -1)
    {
      buffer[0] = '\0';
      return;
    }
  buffer[length] = '\0';
#elif defined(MACOS__)
  uint32 size = SYS_MAX_PATH_SIZE;
  if (_NSGetExecutablePath (buffer, &size) != 0)
    buffer[0] = '\0';
#else
  buffer[0] = '\0';
#endif
}

void *sys_load_dynlib (const char *path)
{
#ifdef WINDOWS__
  return (void *)LoadLibraryA (path);
#elif defined(LINUX__) || defined(MACOS__)
  return dlopen (path, RTLD_LAZY | RTLD_LOCAL);
#endif
  return NULL;
}

void sys_unload_dynlib (void *handle)
{
#ifdef WINDOWS__
  FreeLibrary ((HMODULE)handle);
#elif defined(LINUX__) || defined(MACOS__)
  dlclose (handle);
#endif
}

void *sys_dynlib_symbol (void *handle, const char *name)
{
#ifdef WINDOWS__
  return (void *)GetProcAddress ((HMODULE)handle, name);
#elif defined(LINUX__) || defined(MACOS__)
  return dlsym (handle, name);
#endif
  return NULL;
}

SYS_Dir sys_dir_open (const char *path)
{
  $assert (path != NULL, "");

#ifdef WINDOWS__
  char pattern[SYS_MAX_PATH_SIZE];
  int  written = snprintf (pattern, sizeof pattern, "%s\\*", path);
  if (written < 0 || (usize)written >= sizeof pattern)
    return NULL;

  SYS_Dir_Header *header = (SYS_Dir_Header *)sys_alloc (sizeof *header);
  HANDLE          handle = FindFirstFileA (pattern, &header->data);

  if (handle == INVALID_HANDLE_VALUE)
    {
      sys_free ((void **)&header);
      return NULL;
    }

  header->handle  = handle;
  header->pending = true;

  return (SYS_Dir)header;
#else
  DIR *handle = opendir (path);
  if (handle == NULL)
    return NULL;

  SYS_Dir_Header *header = (SYS_Dir_Header *)sys_alloc (sizeof *header);
  header->handle         = handle;

  return (SYS_Dir)header;
#endif
}

bool sys_dir_next (SYS_Dir dir, char name[SYS_MAX_NAME_SIZE], SYS_Entry_Kind *kind)
{
  $assert (dir != NULL && name != NULL && kind != NULL, "");

  SYS_Dir_Header *header = (SYS_Dir_Header *)dir;

#ifdef WINDOWS__
  for (;;)
    {
      if (header->pending)
        header->pending = false;
      else if (!FindNextFileA (header->handle, &header->data))
        return false;

      const char *entry = header->data.cFileName;
      if (sys_dir_is_dot (entry))
        continue;

      usize length = strlen (entry);
      if (length >= SYS_MAX_NAME_SIZE)
        continue;

      memcpy (name, entry, length + 1);

      DWORD attributes = header->data.dwFileAttributes;
      if (attributes & FILE_ATTRIBUTE_REPARSE_POINT)
        *kind = SYS_ENTRY_OTHER;
      else if (attributes & FILE_ATTRIBUTE_DIRECTORY)
        *kind = SYS_ENTRY_DIRECTORY;
      else
        *kind = SYS_ENTRY_FILE;

      return true;
    }
#else
  struct dirent *e;
  while ((e = readdir (header->handle)) != NULL)
    {
      const char *entry = e->d_name;
      if (sys_dir_is_dot (entry))
        continue;

      usize length = strlen (entry);
      if (length >= SYS_MAX_NAME_SIZE)
        continue;

      memcpy (name, entry, length + 1);

      *kind = SYS_ENTRY_OTHER;
#ifdef DT_UNKNOWN
      if (e->d_type == DT_REG)
        {
          *kind = SYS_ENTRY_FILE;
          return true;
        }

      if (e->d_type == DT_DIR)
        {
          *kind = SYS_ENTRY_DIRECTORY;
          return true;
        }

      if (e->d_type != DT_UNKNOWN)
        return true;
#endif
      struct stat st;
      if (fstatat (dirfd (header->handle), entry, &st, AT_SYMLINK_NOFOLLOW) == 0)
        {
          if (S_ISREG (st.st_mode))
            *kind = SYS_ENTRY_FILE;
          else if (S_ISDIR (st.st_mode))
            *kind = SYS_ENTRY_DIRECTORY;
        }
      return true;
    }
  return false;
#endif
}

void sys_dir_close (SYS_Dir *p_dir)
{
  $assert (p_dir != NULL && *p_dir != NULL, "");

  SYS_Dir_Header *header = (SYS_Dir_Header *)*p_dir;
#ifdef WINDOWS__
  FindClose (header->handle);
#else
  closedir (header->handle);
#endif
  sys_free ((void **)&header);
  *p_dir = NULL;
}

uint64 sys_file_mtime (const char *path)
{
  $assert (path != NULL, "");

#ifdef WINDOWS__
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExA (path, GetFileExInfoStandard, &data))
    return 0;
  ULARGE_INTEGER t = { .LowPart = data.ftLastWriteTime.dwLowDateTime, .HighPart = data.ftLastWriteTime.dwHighDateTime };
  return (uint64)t.QuadPart * 100ull;
#else
  struct stat st;
  if (stat (path, &st) != 0)
    return 0;
#ifdef MACOS__
  return (uint64)st.st_mtimespec.tv_sec * 1000000000ull + (uint64)st.st_mtimespec.tv_nsec;
#else
  return (uint64)st.st_mtim.tv_sec * 1000000000ull + (uint64)st.st_mtim.tv_nsec;
#endif
#endif
}

#endif // MEC_IMPL
#endif // MEC_SYS_H
