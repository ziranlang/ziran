# Covers: stdlib.this
import this
import this as again

print(this is again, len(this.d), this.s.splitlines()[0])
print(''.join(this.d[letter] for letter in 'Clguba'))
print(all(this.d[value] == key for key, value in this.d.items()))
