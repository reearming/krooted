#!/bin/sh

KERNEL_ROOT=$(pwd)
REPO_OWNER="reearming"
REPO="rooted"

rm -rf rooted
git clone "https://github.com/$REPO_OWNER/$REPO" -b builtin
rm -rf rooted/.git

ln -sfn "$PWD/rooted/drivers/rooted" drivers/rooted

grep "obj-\$(CONFIG_ROOTED)   += rooted/" drivers/Makefile > /dev/null || echo "obj-\$(CONFIG_ROOTED)   += rooted/" >> drivers/Makefile

grep "rooted/" .gitignore > /dev/null || echo "rooted/" >> .gitignore
