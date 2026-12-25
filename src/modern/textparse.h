/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_TEXTPARSE_H
#define MODERN_TEXTPARSE_H

#include <QPlainTextEdit>
#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace modern
{
	// True for lines that contain filenames/destinations where a '%' is not a progress value.
	bool isNonProgressLogLine( const QString& line ) ;

	// Extracts the last percentage value (0..100) from a single progress line, or < 0 if none.
	double extractLineProgress( const QString& line ) ;

	// Legacy symbols still defined in extras.cpp until Wave 3 replaces them with textparse.cpp.
	double progressIn( const QString& text ) ;
	QString webLink( const QString& text ) ;
	QStringList webLinks( const QString& text ) ;
	bool isPlaylistLink( const QString& text ) ;

	// Upgraded v7.0.0 implementations in textparse.cpp (alias-free for Wave 2 linkage;
	// Wave 3 removes the duplicates from extras.cpp and promotes these names).
	double parseProgressIn( const QString& text ) ;
	QString parseWebLink( const QString& text ) ;
	QStringList parseWebLinks( const QString& text ) ;
	bool parseIsPlaylistLink( const QString& text ) ;

	struct ParsedLogStatus
	{
		QString text ;
		QString metric ;
		QString hint ;
		double percent = -1 ;
		bool failed = false ;
		bool cancelled = false ;
	} ;

	ParsedLogStatus parseBasicLog( const QPlainTextEdit& log ) ;

	struct ParsedRowText
	{
		QString title ;
		QString metric ;
		QStringList details ;
		double percent = -1 ;
	} ;

	ParsedRowText parseRowText( const QString& text,const QString& title ) ;

	// Strips scheme and leading "www." for compact UI labels.
	QString formatShortUrl( const QString& link ) ;

	// Recognizes major media platforms by URL host (e.g. "YouTube", "TikTok", "Twitch").
	// Returns empty string if the host is not a recognized platform.
	QString detectSiteName( const QString& link ) ;

	// Normalizes "", "90", "1:30", "01:02:03" -> "" / "00:01:30" / "01:02:03".
	// Sets *ok = false on invalid input.
	QString normalizeTimeStamp( const QString& raw,bool * ok = nullptr ) ;

	// Converts a valid timestamp to total seconds, or returns -1 if invalid or empty.
	int parseTimeStampSeconds( const QString& normalized ) ;

	// Formats a byte count such as "0 B", "142.3 MB", "1.84 GB".
	QString formatByteSize( qint64 bytes ) ;

	// Formats a Unix epoch timestamp as "Today", "Yesterday", "MMM d", or "yyyy-MM-dd".
	QString formatShortDate( qint64 epochSecs ) ;
}

#endif
