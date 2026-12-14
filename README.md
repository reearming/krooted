# root solution

i just can't run Nura (postmarketOS) as daily driver on my phone, so i will make android closer to desktop Linux

KProbes and LKM are not supported now, i don't have a GKI device, use manual integration

APM, KPM, SUSFS and everything else but root itself are not supported now


if you keep something that no one but you should be able to read on your phone, you better to look for KernelSU or APatch or Magisk

| kernel | notes |
|--------|-------|
| 5.10+  | no support now |
| 4.19+  | also no support now |
| 4.14-  | at least it works with 4.14 |

tested only with Linux 4.14 on xiaomi-vayu running LineageOS 23.2


# Installation
first, you should build kernel with manual hooks (see builtin branch)

next you need to build su and krooted manager

also you may need modloader if you will use magisk modules

there's a bunch of ways to make su work without interactive shell (as most apps don't have it)

to know which way will be suitable for you, run
```
mount | grep "on / type"
```
if you see something like
```
/dev/... on / type erofs (...)
```
then you should rebuild super partition to make it ext4 without shared_blocks or use systemless method

if you see ext4, run (replace /path/to/root/partition with actual path from previous step output)
```
tune2fs -l /path/to/root/partition | grep -i "Filesystem features"
```
if you see shared_blocks there, then you should rebuild super partition without shared_blocks or use systemless method

## clean way, if you can remount / rw
place su and modloader in /system/bin (or any directory from PATH)

add .rc service to run su --daemon as root in /system/etc/init

for example /system/etc/init/krd.rc (if you've placed them not in /system/bin, change /system/bin to actual path)
```
service krd /system/bin/su --daemon
    class main
    user root
    group root
    seclabel u:r:init:s0

service boot_modules /system/bin/modloader --boot
    user root
    group root
    seclabel u:r:init:s0
    oneshot
    disabled

service post_fs_data_modules /system/bin/modloader --post-fs-data
    user root
    group root
    seclabel u:r:su:s0
    oneshot
    disabled

on post-fs-data
    exec_start post_fs_data_modules

on property:sys.boot_completed=1
    start boot_modules
```
then chmod 644 and chown root:root

## systemless (untested)
**krooted modloader won't mount modules without rw partitions!! Use another loader**

you should unpack ramdisk (could be found in boot.img on older devices (often android 12- non-GKI devices) or init_boot.img on modern devices (often android 13+ GKI devices))

place your executables in any directory there

add an .rc service, in ramdisk services are often located in /system/etc/init, /vendor/etc/init/ or /, place it where it works

you need to create a directory, which won't be destroyed after mounting system to /

mount there tmpfs, copy there your executables

then mount overlay to a directory you need (it may be /system, /system/bin or anything else)

repack ramdisk with the same compression method

repack boot.img or init_boot.img

flash it using fastboot or dd


