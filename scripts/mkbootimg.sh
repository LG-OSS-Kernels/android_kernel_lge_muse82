#!/bin/sh
#
# Make boot image including ramdisk image and dt image.

function gettop
{
    local TOPFILE=scripts/mkbootimg.sh
    if [ -n "$TOP" -a -f "$TOP/$TOPFILE" ] ; then
        echo $TOP
    else
        if [ -f $TOPFILE ] ; then
            # The following circumlocution (repeated below as well) ensures
            # that we record the true directory name and not one that is
            # faked up with symlink names.
            PWD= /bin/pwd
        else
            # We redirect cd to /dev/null in case it's aliased to
            # a command that prints something as a side-effect
            # (like pushd)
            local HERE=$PWD
            T=
            while [ \( ! \( -f $TOPFILE \) \) -a \( $PWD != "/" \) ]; do
                cd .. > /dev/null
                T=`PWD= /bin/pwd`
            done
            cd $HERE > /dev/null
            if [ -f "$T/$TOPFILE" ]; then
                echo $T
            fi
        fi
    fi
}

KERNEL_PATH=$(gettop)

echo $KERNEL_PATH

$KERNEL_PATH/scripts/mkimage $KERNEL_PATH/arch/arm/boot/zImage KERNEL 0xffffffff > $KERNEL_PATH/arch/arm/boot/kernel
$KERNEL_PATH/scripts/mkbootimg  --kernel $KERNEL_PATH/arch/arm/boot/kernel --ramdisk $KERNEL_PATH/arch/arm/boot/ramdisk.img  --output $KERNEL_PATH/arch/arm/boot/boot.img