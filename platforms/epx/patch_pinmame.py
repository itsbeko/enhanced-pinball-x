"""PinMAME sous Linux : sem_timedwait attend une heure absolue, le code lui donnait une durée -> réveil immédiat, boucle à vide
et palette recalculée (512 pow) à chaque tour. Voir src/cpuexec.c, time_fence_wait."""
import sys
p=sys.argv[1]+"/src/cpuexec.c"; s=open(p,newline="").read(); crlf="\r\n" in s; s=s.replace("\r\n","\n")
a="""	int ns = max((int)ceil(secs * 1000000000.), 1);
	struct timespec wait_length;
	wait_length.tv_sec = 0ul;
	wait_length.tv_nsec = ns;
	return time_fence_is_supported() && (sem_timedwait(&time_fence_semaphore, &wait_length) == 0);
"""
b="""	struct timespec until;
	long long ns;
	int r;
	if (!time_fence_is_supported())
		return 0;
	/* sem_timedwait expects an absolute CLOCK_REALTIME date, not a duration */
	clock_gettime(CLOCK_REALTIME, &until);
	ns = (long long)until.tv_nsec + max((int)ceil(secs * 1000000000.), 1);
	until.tv_sec += (time_t)(ns / 1000000000LL);
	until.tv_nsec = (long)(ns % 1000000000LL);
	do
		r = sem_timedwait(&time_fence_semaphore, &until);
	while (r != 0 && errno == EINTR);
	return r == 0;
"""
if b not in s:
    assert s.count(a)==1; s=s.replace(a,b).replace("#include <semaphore.h>\n","#include <semaphore.h>\n#include <errno.h>\n#include <time.h>\n",1)
    open(p,"w",newline="").write(s.replace("\n","\r\n") if crlf else s)
print("pinmame corrige")
