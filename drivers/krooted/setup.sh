#!/bin/sh

KERNEL_ROOT=$(pwd)
REPO_OWNER="reearming"
REPO="krooted"

rm -rf $REPO
git clone "https://github.com/$REPO_OWNER/$REPO" -b builtin
rm -rf $REPO/.git

ln -sfn "$PWD/$REPO/drivers/krooted" drivers/$REPO

grep "obj-\$(CONFIG_KROOTED)   += $REPO/" drivers/Makefile > /dev/null || echo "obj-\$(CONFIG_KROOTED)   += $REPO/" >> drivers/Makefile

grep "$REPO/" .gitignore > /dev/null || echo "$REPO/" >> .gitignore

grep "source \"drivers/$REPO/Kconfig\"" drivers/Kconfig > /dev/null || sed -i '/endmenu/i source "drivers/krooted/Kconfig"\n' drivers/Kconfig
