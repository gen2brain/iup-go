/** \file
 * \brief EFL main loop integration
 *
 * See Copyright Notice in "iup.h"
 */

#include <stdlib.h>

#ifndef _WIN32
#include <dlfcn.h>
#endif

#include "iup.h"
#include "iupcbs.h"

#include "iup_str.h"
#include "iup_drv.h"
#include "iup_loop.h"
#include "iup_object.h"
#include "iup_thread.h"

#include "iupefl_drv.h"

#ifdef _WIN32
#include <windows.h>
#undef interface
#endif


static int efl_mainloop = 0;
static int efl_exitmainloop = 0;

static IFidle efl_idle_cb = NULL;
static Ecore_Idler* efl_idler = NULL;

#define EFL_MODAL_LOOP_MAX_DEPTH 10
static int efl_modal_loop_level = 0;
static int efl_modal_loop_exit_flag[EFL_MODAL_LOOP_MAX_DEPTH] = {0};

/* Dynamic loading of efl_loop_message_pending_flush (requires EFL to be patched) */
typedef void (*efl_loop_message_pending_flush_fn)(Eo* obj);
static efl_loop_message_pending_flush_fn efl_pending_flush_func = NULL;
static int efl_pending_flush_checked = 0;

IUP_DRV_API void iupeflMessagePendingFlush(Eo* loop)
{
  if (!efl_pending_flush_checked)
  {
    efl_pending_flush_checked = 1;
#ifdef _WIN32
    {
      HMODULE hmod = GetModuleHandleA("efl");
      if (!hmod) hmod = GetModuleHandleA("libefl");
      if (hmod)
        efl_pending_flush_func = (efl_loop_message_pending_flush_fn)GetProcAddress(hmod, "efl_loop_message_pending_flush");
    }
#else
    efl_pending_flush_func = (efl_loop_message_pending_flush_fn)dlsym(RTLD_DEFAULT, "efl_loop_message_pending_flush");
#endif
  }
  if (efl_pending_flush_func)
    efl_pending_flush_func(loop);
}

/****************************************************************************
 * Idle Function
 ****************************************************************************/

static Eina_Bool eflIdlerCallback(void* data)
{
  (void)data;

  if (efl_idle_cb)
  {
    int ret = efl_idle_cb();
    if (ret == IUP_CLOSE)
    {
      efl_idle_cb = NULL;
      efl_idler = NULL;
      IupExitLoop();
      return ECORE_CALLBACK_CANCEL;
    }
    if (ret == IUP_IGNORE)
    {
      efl_idle_cb = NULL;
      efl_idler = NULL;
      return ECORE_CALLBACK_CANCEL;
    }
    return ECORE_CALLBACK_RENEW;
  }

  efl_idler = NULL;
  return ECORE_CALLBACK_CANCEL;
}

IUP_SDK_API void iupdrvSetEntryFunction(Icallback func)
{
  (void)func;
}

IUP_SDK_API void* iupdrvNativeScopeBegin(void)
{
  return NULL;
}

IUP_SDK_API void iupdrvNativeScopeEnd(void* scope)
{
  (void)scope;
}

IUP_SDK_API void iupdrvSetIdleFunction(Icallback func)
{
  if (efl_idler)
  {
    ecore_idler_del(efl_idler);
    efl_idler = NULL;
  }

  efl_idle_cb = (IFidle)func;

  if (efl_idle_cb)
    efl_idler = ecore_idler_add(eflIdlerCallback, NULL);
}

/****************************************************************************
 * Main Loop
 ****************************************************************************/

IUP_SDK_API void IupExitLoop(void)
{
  char* exit_loop = IupGetGlobal("EXITLOOP");
  if (efl_mainloop > 1 || !exit_loop || iupStrBoolean(exit_loop))
  {
    int i;
    efl_exitmainloop = 1;
    for (i = 0; i < efl_modal_loop_level; i++)
      efl_modal_loop_exit_flag[i] = 1;
    if (efl_mainloop == 1)
    {
      iupeflMessagePendingFlush(efl_main_loop_get());
      ecore_main_loop_quit();
    }
  }
}

IUP_SDK_API int IupMainLoopLevel(void)
{
  return efl_mainloop;
}

IUP_SDK_API int IupMainLoop(void)
{
  static int has_done_entry = 0;

  if (has_done_entry == 0)
  {
    has_done_entry = 1;
    iupLoopCallEntryCb();
  }

  efl_mainloop++;
  efl_exitmainloop = 0;

  if (efl_mainloop == 1)
  {
    ecore_main_loop_begin();
  }
  else
  {
    Eo* loop = efl_main_loop_get();
    while (!efl_exitmainloop)
    {
      iupeflMessagePendingFlush(loop);
      ecore_main_loop_iterate_may_block(EINA_TRUE);
    }
  }

  efl_exitmainloop = 0;
  efl_mainloop--;

  if (efl_mainloop == 0)
    iupLoopCallExitCb();

  return IUP_NOERROR;
}

static int eflLoopStepResult(void)
{
  if (!efl_exitmainloop)
    return IUP_DEFAULT;

  if (efl_mainloop == 0)
    efl_exitmainloop = 0;
  return IUP_CLOSE;
}

IUP_SDK_API int IupLoopStepWait(void)
{
  ecore_main_loop_iterate_may_block(EINA_TRUE);
  return eflLoopStepResult();
}

/****************************************************************************
 * Modal Loop Support
 ****************************************************************************/

IUP_DRV_API void iupeflModalLoopRun(Eo* modal_win)
{
  int level, i;
  Eo* loop = efl_main_loop_get();

  if (efl_modal_loop_level >= EFL_MODAL_LOOP_MAX_DEPTH)
    return;

  iupeflMessagePendingFlush(loop);

  if (!efl_pending_flush_func)
  {
    fprintf(stderr, "IUP: efl_loop_message_pending_flush not found. Modal dialogs require patched EFL.\n");
    return;
  }

  (void)modal_win;

  level = efl_modal_loop_level;
  efl_modal_loop_level++;
  efl_modal_loop_exit_flag[level] = 0;

  while (!efl_modal_loop_exit_flag[level])
  {
    iupeflMessagePendingFlush(loop);
    ecore_main_loop_iterate_may_block(EINA_TRUE);
  }

  iupeflMessagePendingFlush(loop);
  for (i = 0; i < 10; i++)
    ecore_main_loop_iterate_may_block(EINA_FALSE);

  efl_modal_loop_exit_flag[level] = 0;
  efl_modal_loop_level--;
}

static void eflModalLoopWakeup(void* data)
{
  (void)data;
}

IUP_DRV_API void iupeflModalLoopQuit(void)
{
  if (efl_modal_loop_level > 0)
  {
    efl_modal_loop_exit_flag[efl_modal_loop_level - 1] = 1;
    ecore_job_add(eflModalLoopWakeup, NULL);
  }
}

/****************************************************************************
 * Post Message
 ****************************************************************************/

typedef struct _IeflPostMessage
{
  Ihandle* ih;
  char* s;
  int i;
  double d;
  void* p;
  struct _IeflPostMessage* next;
} IeflPostMessage;

static IeflPostMessage* efl_post_head = NULL;
static IeflPostMessage* efl_post_tail = NULL;
static void* efl_post_mutex = NULL;
static Ecore_Idler* efl_post_idler = NULL;

static Eina_Bool eflPostMessageDrain(void* data)
{
  IeflPostMessage* msg;
  int more;
  (void)data;

  iupdrvMutexLock(efl_post_mutex);
  msg = efl_post_head;
  efl_post_head = NULL;
  efl_post_tail = NULL;
  iupdrvMutexUnlock(efl_post_mutex);

  while (msg)
  {
    IeflPostMessage* next = msg->next;

    if (iupObjectCheck(msg->ih))
    {
      IFnsidv cb = (IFnsidv)IupGetCallback(msg->ih, "POSTMESSAGE_CB");
      if (cb)
      {
        if (cb(msg->ih, msg->s, msg->i, msg->d, msg->p) == IUP_CLOSE)
          IupExitLoop();
      }
    }

    if (msg->s)
      free(msg->s);
    free(msg);
    msg = next;
  }

  iupdrvMutexLock(efl_post_mutex);
  more = (efl_post_head != NULL);
  if (!more)
    efl_post_idler = NULL;
  iupdrvMutexUnlock(efl_post_mutex);

  return more ? ECORE_CALLBACK_RENEW : ECORE_CALLBACK_CANCEL;
}

static void eflPostMessageRun(void)
{
  Ecore_Idler* idler = efl_post_idler;
  if (idler && eflPostMessageDrain(NULL) == ECORE_CALLBACK_CANCEL)
    ecore_idler_del(idler);
}

IUP_SDK_API int IupLoopStep(void)
{
  ecore_main_loop_iterate();

  if (efl_post_idler)
    eflPostMessageRun();

  if (efl_idler)
  {
    Ecore_Idler* idler = efl_idler;
    if (eflIdlerCallback(NULL) == ECORE_CALLBACK_CANCEL)
      ecore_idler_del(idler);
  }

  return eflLoopStepResult();
}

IUP_SDK_API void IupFlush(void)
{
  int count = 0;
  Eo* loop = efl_main_loop_get();

  IFidle old_idle_cb = NULL;
  if (efl_idle_cb)
  {
    old_idle_cb = efl_idle_cb;
    iupdrvSetIdleFunction(NULL);
  }

  iupeflMessagePendingFlush(loop);

  while (count < 100 && ecore_main_loop_iterate_may_block(EINA_FALSE))
    count++;

  eflPostMessageRun();

  if (old_idle_cb)
    iupdrvSetIdleFunction((Icallback)old_idle_cb);
}

static void eflPostMessageArm(void* data)
{
  (void)data;
  if (!efl_post_idler)
    efl_post_idler = ecore_idler_add(eflPostMessageDrain, NULL);
}

IUP_SDK_API void IupPostMessage(Ihandle* ih, const char* s, int i, double d, void* p)
{
  IeflPostMessage* msg = (IeflPostMessage*)malloc(sizeof(IeflPostMessage));
  int wake;

  msg->ih = ih;
  msg->s = s ? iupStrDup(s) : NULL;
  msg->i = i;
  msg->d = d;
  msg->p = p;
  msg->next = NULL;

  iupdrvMutexLock(efl_post_mutex);
  wake = (efl_post_head == NULL);
  if (efl_post_tail)
    efl_post_tail->next = msg;
  else
    efl_post_head = msg;
  efl_post_tail = msg;
  iupdrvMutexUnlock(efl_post_mutex);

  if (wake)
  {
    if (eina_main_loop_is())
      eflPostMessageArm(NULL);
    else
      ecore_main_loop_thread_safe_call_async(eflPostMessageArm, NULL);
  }
}

IUP_DRV_API void iupeflLoopInit(void)
{
  if (!efl_post_mutex)
    efl_post_mutex = iupdrvMutexCreate();
}

IUP_DRV_API void iupeflLoopCleanup(void)
{
  if (efl_idler)
  {
    ecore_idler_del(efl_idler);
    efl_idler = NULL;
  }
  efl_idle_cb = NULL;

  if (efl_post_idler)
  {
    ecore_idler_del(efl_post_idler);
    efl_post_idler = NULL;
  }

  while (efl_post_head)
  {
    IeflPostMessage* next = efl_post_head->next;
    if (efl_post_head->s)
      free(efl_post_head->s);
    free(efl_post_head);
    efl_post_head = next;
  }
  efl_post_tail = NULL;

  if (efl_post_mutex)
  {
    iupdrvMutexDestroy(efl_post_mutex);
    efl_post_mutex = NULL;
  }

  while (efl_mainloop > 0)
  {
    efl_exitmainloop = 1;
    ecore_main_loop_quit();
    efl_mainloop--;
  }
}
