# Covers: stdlib.enum.STRICT stdlib.enum.KEEP stdlib.enum.NAMED_FLAGS stdlib.enum.EnumCheck
from enum import STRICT, KEEP, NAMED_FLAGS, EnumCheck
print(STRICT.name, str(KEEP), NAMED_FLAGS is EnumCheck.NAMED_FLAGS, list(EnumCheck))
