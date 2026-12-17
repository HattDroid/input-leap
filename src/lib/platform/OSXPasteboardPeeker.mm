/*
 * Quantum vKVM -- mouse and keyboard sharing utility
 * Copyright (C) 2013-2016 Symless Ltd.
 *
 * This package is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * found in the file LICENSE that should have accompanied this file.
 *
 * This package is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 */

#import "platform/OSXPasteboardPeeker.h"

#import <Foundation/Foundation.h>
#import <CoreData/CoreData.h>
#import <Cocoa/Cocoa.h>

namespace qvkvm {

CFStringRef
getDraggedFileURL()
{
	// the string is returned retained, the rest is freed by the pool: nothing
	// drains one in the program's event loop
	NSMutableString* string = [[NSMutableString alloc] initWithCapacity:0];

	@autoreleasepool {
		NSString* pbName = NSDragPboard;
		NSPasteboard* pboard = [NSPasteboard pasteboardWithName:pbName];

		// the first file only: a drag carries one file name.  each name was
		// followed by @"\0", which is an empty string, so several files
		// became one path that doesn't exist
		NSArray* files = [pboard propertyListForType:NSFilenamesPboardType];
		if ([files count] > 0) {
			[string appendString: (NSString*)[files objectAtIndex:0]];
		}
	}

	return (CFStringRef)string;
}

} // namespace qvkvm
