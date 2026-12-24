ADD A LANGUAGE
==============

Every file in this folder that ends in .po is a language. Its name is what the
menus show: "Deutsch.po" is chosen as Deutsch, in the launcher (Play > Language)
or in the game (F1 > Language...). Somebody gave you such a file? Put it here,
that's all.


To make one yourself
--------------------

1. In the launcher, on the page Play, choose "Write out all texts". It writes the
   file "All texts.pot" into this folder: about 4,600 texts from your own disc, with
   what the Japanese original says as a comment.
2. Copy it and name the copy after your language, for example "Deutsch.po".
3. Open the copy. Poedit (free, for Windows, Mac and Linux) is made for such files;
   any editor that saves as UTF-8 works too. Write your version after msgstr:

       msgid "Which one?"
       msgstr "Welches?"

   Whatever is still empty appears in English, so you can play and look at it from
   the first line on. Choose the language again in F1 > Language... to read the file
   anew; the next text is in it.
4. "Check the languages" in the launcher says how far you are, and which lines the
   game can't show.
5. To give it to others, choose "Make copies for sharing". The copy has your
   translation, but instead of the English and Japanese lines only a number for each,
   because those belong to their makers. Keep your own file for further work.

The same English line needs only one translation, wherever it appears.


What stands in { }
------------------

Keep these where they belong in your sentence. A line break in the text is a new line
in the game, but long lines also break by themselves.

    {wait}                   waits for a button
    {clear}                  empties the window
    {pause 30}               waits that many sixtieths of a second
    {speed 2}                how fast the letters come; 0 is at once
    {b} {/b}                 bold
    {c2} ... {/c}            a colour (1 white, 2 yellow, 3 green, 4 grey or red, 5 light
                             blue, 7 pink), and the one before it again
    {name 1}                 the name of a character; {name 126} is whoever acts
    {text}  {text 2}         something that is filled in, such as an item
    {number}  {number 2}     a number that is filled in
    {normal} {narrow} {small}   which letters; {/font} are those before
    {window 9 13 13 3}       opens a window: from the left, from the top, how wide, how
                             high, in squares of 8 dots. The screen has 32 by 28 of them.
                             Make it wider if your words need more room.
    {box ...}                the same with a wider margin;  {close} closes it
    {x 18} {y 7}             goes to that place in the window, in steps of 4 dots
    {choice}                 one of the choices of a menu begins here
    {left} {right} {up} {down}   one step of 4 dots
    {_} {<} {>} {@} {#} ...  gaps of several widths, to line things up

In lines marked "port" (msgctxt "port") a # stands for any number.


Letters
-------

The game's own letters are those of English. All letters with accents of the European
languages, Greek and Cyrillic are there too, made to match, also when "Letters drawn as
outlines" is on. There is no way yet to show Chinese, Korean, Arabic, Hebrew, Thai or
the double accents of Vietnamese. (Japanese is in the game already: it is the original.)


How much fits
-------------

A conversation: about 250 letters in one text, up to 400 if many of them are long; the
check tells you. Names of items: about 18 letters. A line in a film: two rows of about
40 letters; a longer text is spread over both by itself.

What is painted into pictures (the title, "A Tale From Dragon's Nest", the credits) is
not text and stays as it is.
