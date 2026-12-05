/** \file
 * \brief Drag & drop type names as UTIs, shared by the Cocoa and CocoaTouch drivers
 *
 * See Copyright Notice in "iup.h"
 */

#import <Foundation/Foundation.h>

#include <ctype.h>
#include <string.h>

#include "iup.h"

#include "iup_attrib.h"
#include "iup_str.h"

#include "iupcocoa_dragtype.h"


static int cocoaDragTypeIsUti(const char* name)
{
  const char* c;
  if (!strchr(name, '.'))
    return 0;
  for (c = name; *c; c++)
  {
    if (!isalnum((unsigned char)*c) && *c != '.' && *c != '-')
      return 0;
  }
  return 1;
}

NSString* iupcocoaDragTypeToUti(const char* name)
{
  NSMutableString* uti;
  const unsigned char* c;

  if (!name || !name[0])
    return @"";

  if (cocoaDragTypeIsUti(name))
    return [NSString stringWithUTF8String:name];

  uti = [NSMutableString stringWithString:@"org.iup-go.type."];
  for (c = (const unsigned char*)name; *c; c++)
  {
    if (isalnum(*c))
      [uti appendFormat:@"%c", *c];
    else
      [uti appendFormat:@"-%02X", *c];
  }
  return uti;
}

void iupcocoaDragTypeFromUti(Ihandle* ih, const char* types_attrib, NSString* uti, NSString* (*type_to_uti)(const char*), char* name, int name_size)
{
  char* value = iupAttribGet(ih, types_attrib);
  char value_copy[256];
  char value_temp1[256];
  char value_temp2[256];

  if (value)
  {
    iupStrCopyN(value_copy, sizeof(value_copy), value);
    while (iupStrToStrStr(value_copy, value_temp1, sizeof(value_temp1), value_temp2, sizeof(value_temp2), ',') > 0)
    {
      if (value_temp1[0] && [type_to_uti(value_temp1) isEqualToString:uti])
      {
        iupStrCopyN(name, name_size, value_temp1);
        return;
      }

      if (iupStrEqualNoCase(value_temp2, value_temp1))
        break;

      iupStrCopyN(value_copy, sizeof(value_copy), value_temp2);
    }
  }

  iupStrCopyN(name, name_size, [uti UTF8String]);
}
