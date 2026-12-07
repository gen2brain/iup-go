/** \file
 * \brief Secret (no keyring in the browser)
 *
 * See Copyright Notice in "iup.h"
 */

#include "iup.h"
#include "iup_secret.h"


IUP_SDK_API int iupdrvSecretIsAvailable(void)
{
  return 0;
}

IUP_SDK_API void iupdrvSecretStart(IsecretRequest* req)
{
  iupSecretDone(req, IUP_SECRET_UNSUPPORTED, "the browser has no keyring");
}
