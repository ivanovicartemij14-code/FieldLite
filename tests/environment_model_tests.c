#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#include <stdio.h>
int main(int argc, char **argv) {
  cgltf_options opt = {0};
  int failures = 0;
  for (int i = 1; i < argc; ++i) {
    cgltf_data *d = NULL;
    cgltf_result r = cgltf_parse_file(&opt, argv[i], &d);
    if (!r) r = cgltf_load_buffers(&opt, d, argv[i]);
    if (!r) r = cgltf_validate(d);
    if (r || d->meshes_count == 0) {
      fprintf(stderr,"%s: cgltf result %d\n",argv[i],r);
      ++failures;
    }
    cgltf_free(d);
  }
  printf("%d/%d models valid\n", argc-1-failures, argc-1);
  return failures != 0;
}
