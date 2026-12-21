.PHONY: firmware sim test clean

firmware:
	sh build.sh

sim:
	sh build.sh --host

test: sim
	mkdir -p app/build/test
	cc -O2 -Wall -Wextra -Werror -Iapp/src -Ifm1-base/include app/tests/dsp_test.c app/src/rmi_dsp.c app/src/rmi_patch.c app/src/rmi_arp.c app/src/rmi_fx_mistress.c -lm -o app/build/test/dsp_test
	app/build/test/dsp_test
	app/build/host/rmi74_host app/tests/full.txt app/build/test

clean:
	rm -rf app/build
