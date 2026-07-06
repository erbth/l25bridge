#include <cstdio>
#include <cstdlib>
#include <string>
#include <stdexcept>
#include "bridge.h"

using namespace std;


void main_exc(const string& port_a, const string& port_b)
{
	Bridge b(port_a, port_b);
	b.main();
}


int main(int argc, char** argv)
{
	try
	{
		/* Parse commandline arguments */
		if (argc != 3)
		{
			fprintf(stderr, "Usage: %s <port A> <port B>\n",
					argc > 0 ? argv[0] : "?");

			return EXIT_FAILURE;
		}

		main_exc(argv[1], argv[2]);
	}
	catch (const exception& e)
	{
		fprintf(stderr, "ERROR: %s\n", e.what());
		return EXIT_FAILURE;
	}

	return EXIT_SUCCESS;
}
