/*
 * One UI draws at 1080x2220 but the composer ran the panel at 1440x2960, so the GPU had to enlarge
 * every moving frame. The S8+ panel chip can do that itself (Samsung calls it DSU mode 2), and the
 * kernel switches it when a frame carries a "DSU" window. This replaces two ioctl() calls:
 * the screen size query answers 1080x2220, and each frame asks for DSU mode 2.
 */
enum { FBIOGET_VSCREENINFO = 0x4600, WIN_CONFIG_LONG = 0x466846d1,
       SHORT_WORDS = 1408 / 4, LONG_WORDS = 1640 / 4, DSU = 1408 / 4 };

#ifdef TEST
long sys_ioctl(long fd, long req, void *arg);
#else
static inline __attribute__((always_inline)) long sys_ioctl(long fd, long req, void *arg)
{
	register long x0 __asm__("x0") = fd;
	register long x1 __asm__("x1") = req;
	register void *x2 __asm__("x2") = arg;
	register long x8 __asm__("x8") = 29;
	__asm__ volatile("svc #0" : "+r"(x0) : "r"(x1), "r"(x2), "r"(x8) : "memory", "cc");
	return x0;
}
#endif

int daros_ioctl(int fd, unsigned int req, int *arg)
{
	volatile int frame[LONG_WORDS];
	long ret;
	int i;

	if (req == FBIOGET_VSCREENINFO) {
		ret = sys_ioctl(fd, req, arg);
		if (ret == 0 && arg[0] == 1440 && arg[1] == 2960) {
			arg[0] = 1080;
			arg[1] = 2220;
		}
	} else {
		for (i = 0; i < LONG_WORDS; i++)
			frame[i] = i < SHORT_WORDS ? arg[i] : 0;
		frame[DSU + 4] = 1080;	/* right */
		frame[DSU + 5] = 2220;	/* bottom */
		frame[DSU + 6] = 2;	/* mode */
		ret = sys_ioctl(fd, WIN_CONFIG_LONG, (void *)frame);
		for (i = 0; i < SHORT_WORDS; i++)
			arg[i] = frame[i];
	}
	return ret < 0 ? -1 : (int)ret;
}
