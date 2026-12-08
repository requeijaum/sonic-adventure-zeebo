# make -f game.mk -f ../zeebo-x86/print.mk OUT=... printobjs  -> lista de objetos e programas do jogo
printobjs:
	@echo $(OBJS) | tr ' ' '\n'
printprogs:
	@echo $(PROGRAMS) | tr ' ' '\n'
