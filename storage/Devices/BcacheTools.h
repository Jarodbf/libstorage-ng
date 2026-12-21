/*
 * Copyright (c) 2026 Jarod Boulanger-Flémal
 *
 * All Rights Reserved.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of version 2 of the GNU General Public License as published
 * by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 */


#ifndef STORAGE_BCACHE_TOOLS_H
#define STORAGE_BCACHE_TOOLS_H


// Debian: bcache without the "bcache" tool of bcache-tools 1.1.
//
// SUSE ships bcache-tools 1.1 with the "bcache" command (make, register,
// attach, detach, set-cachemode, unregister). Debian 12 has bcache-tools 1.0.8:
// only make-bcache and bcache-super-show, the rest is done by the kernel
// interface in sysfs (Documentation/admin-guide/bcache.rst), which is what the
// "bcache" command does too. When BCACHE_BIN exists it is used as upstream.


#include <string>
#include <vector>
#include <fstream>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>

#include "storage/Utils/StorageDefines.h"
#include "storage/Utils/SystemCmd.h"
#include "storage/Utils/LoggerImpl.h"
#include "storage/Utils/ExceptionImpl.h"
#include "storage/Utils/Udev.h"


#define MAKE_BCACHE_BIN "/usr/sbin/make-bcache"
#define MODPROBE_BIN "/sbin/modprobe"


namespace storage
{
    namespace bcache_tools
    {

	inline bool
	has_bcache_bin()
	{
	    return access(BCACHE_BIN, X_OK) == 0;
	}


	// Writes value to a sysfs attribute, throws on error.
	inline void
	sysfs_write(const std::string& path, const std::string& value)
	{
	    y2mil("sysfs write " << path << " <- " << value);

	    std::ofstream file(path);
	    file << value << std::endl;
	    file.close();

	    if (file.fail())
		ST_THROW(Exception("writing '" + value + "' to " + path + " failed"));
	}


	// sysfs directory of a block device (/sys/dev/block/MAJOR:MINOR), found
	// through its device node so that devices created in the same commit work.
	inline std::string
	sysfs_dir(const std::string& device)
	{
	    struct stat st;
	    if (stat(device.c_str(), &st) != 0 || !S_ISBLK(st.st_mode))
		ST_THROW(Exception("not a block device: " + device));

	    return SYSFS_DIR "/dev/block/" + std::to_string(major(st.st_rdev)) + ":" +
		std::to_string(minor(st.st_rdev));
	}


	// Waits until a sysfs path is gone (the kernel releases bcache devices
	// asynchronously after "stop" or "unregister"), at most timeout seconds.
	inline void
	wait_for_removal(const std::string& path, int timeout = 20)
	{
	    for (int i = 0; i < timeout * 10; ++i)
	    {
		if (access(path.c_str(), F_OK) != 0)
		    return;
		usleep(100000);
	    }

	    y2war("still there after " << timeout << " s: " << path);
	}


	// Loads the bcache module and registers a bcache device (backing or
	// caching). An already registered device is not an error: the udev rule of
	// bcache-tools may have registered it first.
	inline void
	register_device(const std::string& device)
	{
	    SystemCmd({ MODPROBE_BIN, "bcache" }, SystemCmd::NoThrow);

	    try
	    {
		sysfs_write(SYSFS_DIR "/fs/bcache/register", device);
	    }
	    catch (const Exception& exception)
	    {
		ST_CAUGHT(exception);
		y2war("bcache register of " << device << " failed (maybe already registered)");
	    }
	}


	// "make-bcache -B|-C device" followed by its registration, as "bcache make".
	// Returns the output of make-bcache (it has the "Set UUID:" line).
	inline std::vector<std::string>
	make(const std::string& option, const std::string& device)
	{
	    SystemCmd cmd({ MAKE_BCACHE_BIN, option, device }, SystemCmd::DoThrow);

	    udev_settle();

	    register_device(device);

	    return cmd.stdout();
	}

    }
}


#endif
