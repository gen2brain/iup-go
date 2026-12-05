/** \file
 * \brief Drag & drop type names as UTIs, shared by the Cocoa and CocoaTouch drivers
 *
 * See Copyright Notice in "iup.h"
 */

#ifndef __IUPCOCOA_DRAGTYPE_H
#define __IUPCOCOA_DRAGTYPE_H

#import <Foundation/Foundation.h>

#include "iup.h"

#ifdef __cplusplus
extern "C" {
#endif

NSString* iupcocoaDragTypeToUti(const char* name);
void iupcocoaDragTypeFromUti(Ihandle* ih, const char* types_attrib, NSString* uti, NSString* (*type_to_uti)(const char*), char* name, int name_size);

#ifdef __cplusplus
}
#endif

#endif
