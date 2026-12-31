extern int getchar(void);

int main(void) {
  unsigned input = getchar();
  unsigned state = 7;
  while (input) {
    if (input & 1) {
      state = state * 3 + input;
    } else {
      state ^= input + 17;
    }
    input >>= 1;
  }
  return state & 255;
}
