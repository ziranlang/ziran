"""Generate the C input for the ZX cleanup benchmark on standard output."""


def source(count=800):
    functions = ''.join(
        f'unsigned f{i}(unsigned x,unsigned y){{for(unsigned i=0;i<8;i++){{'
        f'if((x+i)&1)x=x*33u+y+{i}u;else x=(x>>3)^y; y+=x;}} return x+y;}}\n'
        for i in range(count))
    calls = ''.join(f'x=f{i}(x,{i + 1}u);' for i in range(count))
    return ('#include <stdio.h>\n' + functions + 'int main(void){unsigned x=7;' +
            calls + 'printf("%u\\n",x);return 0;}\n')


if __name__ == '__main__':
    print(source(), end='')
