# b4Lib
a collection of externals and abstractions for Pure Data

*externals:*  
  
**[b4Lib/textmorph]** 
access to rows in a text object like [text get] but with a fractional index, interpolating the values of two rows if possible. Works best when all rows are made of the same amount of floats. Great for creating a macro controller or control additive synthesis.
  
**[b4Lib/rhythm]** 
rhythm pattern generator inspired by, not based on, the monorhythm external of the Motex library. Distributes a pattern over a certain amount of clock ticks. Unlike Euclidian systems the pattern can be defined and more than consequent beats. Externally clocked. Changes can be queued.
  
  
*abstractions:*  
  
**[b4Lib/midiclock]** 
takes in external Midiclock and processed clock  messages to beats. Handles also MMC (Midi Machine Control) messages so you can reset your sequencers.

b4Lib v0.1.0 is available through Pure Data's deken
