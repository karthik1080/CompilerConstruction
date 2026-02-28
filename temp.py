data = []
while True:
	try:
		line = input()
	except:
		break

	data.append(line.split(','))

data.sort()
# for (inp, char, out, tok, ret) in data:
# 	print(f'transition_table[{inp}][{char}] = {out};')

s = set()
for (inp, char, out, tok, ret) in data:
	if not tok or out in s:
		continue
	print(f'token_info[{out}] = {tok};')
	s.add(out)
