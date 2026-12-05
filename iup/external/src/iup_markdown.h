/** \file
 * \brief Markdown to IUP format tags converter.
 *
 * See Copyright Notice in "iup.h"
 *
 */

#ifndef __IUP_MARKDOWN_H
#define __IUP_MARKDOWN_H

#ifdef __cplusplus
extern "C" {
#endif

void iupMarkdownSetValue(Ihandle* ih, const char* markdown_text);
void iupMarkdownAppendValue(Ihandle* ih, const char* markdown_text);
char* iupMarkdownGetValue(Ihandle* ih);
int iupMarkdownFindAnchor(Ihandle* ih, const char* name);

#ifdef __cplusplus
}
#endif

#endif
