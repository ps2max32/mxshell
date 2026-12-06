/* The devices the store installs to (a USB drive or the hard disk), for the
   store's screens and for the shell's downloader. With a system folder (the
   setting system.root, kernel 47: "usb0:/PS2MAX") programs go under it, on
   its device alone. */
#include <mx/dev.h>
#include <mx/mx.h>
#include <mx/setting.h>
#include <string.h>

#include "pn.h"
#include "store.h"

int sdev_with_host, sdev_host_only;

static void dev_base(struct sdev *d, const char *sysroot) {
  u32 l = (u32)strlen(d->root);
  if (sysroot[0] && !strncmp(sysroot, d->root, l) && sysroot[l] == '/')
    mx_snprintf(d->base, sizeof d->base, "%s", sysroot);
  else
    mx_snprintf(d->base, sizeof d->base, "%s/PS2MAX", d->root);
  u32 n = (u32)strlen(d->base);
  while (n > 1 && d->base[n - 1] == '/')
    d->base[--n] = 0;
}

static u32 devs_gen = ~0u;
int sdevs_refresh(void) {
  if (pdevs_gen() == devs_gen && nsdevs)
    return 0;
  devs_gen = pdevs_gen();
  char keep[12];
  mx_snprintf(keep, sizeof keep, "%s", cur_dev >= 0 ? sdevs[cur_dev].root : "");
  struct pdev all[PDEV_MAX];
  int n = pdevs_read(all, PDEV_MAX, sdev_with_host), k = 0;
  char sysroot[48];
  if (mx_setting_get("system.root", sysroot, sizeof sysroot) <= 0)
    sysroot[0] = 0;
  if (!strchr(sysroot, ':'))
    sysroot[0] = 0; /* not a path with a device: none */
  u32 rl = (u32)strcspn(sysroot, ":") + 1; /* "usb0:" */
  /* host: first when asked for (tests) */
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < n && k < SDEV_MAX; i++) {
      if (all[i].kind == MX_DEV_MC || (all[i].kind == MX_DEV_HOST) != (pass == 0) ||
          (sdev_host_only && all[i].kind != MX_DEV_HOST))
        continue;
      /* a system folder: only its device (host: is for tests) */
      if (sysroot[0] && all[i].kind != MX_DEV_HOST && (strlen(all[i].root) != rl || strncmp(all[i].root, sysroot, rl)))
        continue;
      mx_snprintf(sdevs[k].root, sizeof sdevs[k].root, "%s", all[i].root);
      dev_base(&sdevs[k], sysroot);
      mx_snprintf(sdevs[k].name, sizeof sdevs[k].name, "%s", pdev_name(&all[i]));
      sdevs[k].free = all[i].free;
      sdevs[k].writable = !(all[i].flags & MX_DEV_READONLY);
      k++;
    }
  nsdevs = k;
  cur_dev = nsdevs ? 0 : -1;
  for (int i = 0; i < nsdevs; i++)
    if (!strcmp(sdevs[i].root, keep))
      cur_dev = i;
  return 1;
}

int sdev_find(const char *root) {
  for (int i = 0; i < nsdevs; i++)
    if (!strcmp(sdevs[i].root, root))
      return i;
  return -1;
}
