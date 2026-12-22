// docedit.cpp - Document: an editor of documents (.docx) on the desktop (plan item 97)
//
//      deskdoc [file]
//
//      on the PC:   tools/lcc.py sdk/desk/docedit.cpp -o DESKDOC --pages 29
//
// Markdown's editor and its page (markdown.cpp), on a .docx: docx (docx.cpp) gives the document's
// text as Markdown when it opens, and makes a document of it again when it is saved. So a heading
// is a line that starts with #, a list's item one with - or 1., bold is **so**, italic *so*, and
// CTRL+P (or View, Page) shows the page as it reads, which is what a document opens in; RETURN
// goes back to the text. A name without .something gets .docx. Up to 2400 bytes of text.
#define ED_DOCX
#include "markdown.cpp"
