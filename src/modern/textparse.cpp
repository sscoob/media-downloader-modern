/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "textparse.h"

#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QLocale>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QTextBlock>
#include <QUrl>
#include <QUrlQuery>

namespace modern
{
namespace
{
	QString extractMetric( const QString& line,double pct )
	{
		static const QRegularExpression speed( QStringLiteral( "(\\d+(?:\\.\\d+)?\\s*[KMGTP]?i?B/s)" ) ) ;
		static const QRegularExpression eta( QStringLiteral( "(?:ETA|eta)\\s+([0-9:smh]+)" ) ) ;

		QStringList parts ;

		parts.append( QString::number( pct,'f',0 ) + QLatin1Char( '%' ) ) ;

		const auto sm = speed.match( line ) ;

		if( sm.hasMatch() ){

			parts.append( sm.captured( 1 ).simplified() ) ;
		}

		const auto em = eta.match( line ) ;

		if( em.hasMatch() ){

			parts.append( em.captured( 1 ) ) ;
		}

		return parts.join( QString::fromUtf8( " \xc2\xb7 " ) ) ;
	}

	QString errorHintFor( const QString& text )
	{
		if( text.isEmpty() ){

			return {} ;
		}

		if( text.contains( QLatin1String( "HTTP Error 403" ),Qt::CaseInsensitive ) ||
		    text.contains( QLatin1String( "403: Forbidden" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "Access was blocked. Try updating yt-dlp or setting browser cookies in Settings." ) ;
		}

		if( text.contains( QLatin1String( "Sign in to confirm" ),Qt::CaseInsensitive ) ||
		    text.contains( QLatin1String( "not a bot" ),Qt::CaseInsensitive ) ||
		    text.contains( QLatin1String( "cookies-from-browser" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "This site asked for a sign-in check. Pick a browser for cookies in Settings > Engines." ) ;
		}

		if( text.contains( QLatin1String( "Private video" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "This video is private. Sign in with browser cookies in Settings if you have access." ) ;
		}

		if( text.contains( QLatin1String( "Video unavailable" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "This video is unavailable or has been removed." ) ;
		}

		if( text.contains( QLatin1String( "Unsupported URL" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "This link is not supported by the selected engine. Try updating extensions or switching engines." ) ;
		}

		if( text.contains( QLatin1String( "ffmpeg" ),Qt::CaseInsensitive ) &&
		    ( text.contains( QLatin1String( "not installed" ),Qt::CaseInsensitive ) ||
		      text.contains( QLatin1String( "not found" ),Qt::CaseInsensitive ) ||
		      text.contains( QLatin1String( "missing" ),Qt::CaseInsensitive ) ||
		      text.contains( QLatin1String( "required" ),Qt::CaseInsensitive ) ) ){

			return QObject::tr( "FFmpeg is needed to merge or convert this format. Install it or update extensions in Settings." ) ;
		}

		if( text.contains( QLatin1String( "HTTP Error 404" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "The link could not be found. Check that the address is still valid." ) ;
		}

		if( text.contains( QLatin1String( "HTTP Error 429" ),Qt::CaseInsensitive ) ||
		    text.contains( QLatin1String( "Too Many Requests" ),Qt::CaseInsensitive ) ){

			return QObject::tr( "Too many requests were sent. Wait a moment and try again." ) ;
		}

		return {} ;
	}
}

bool isNonProgressLogLine( const QString& line )
{
	const auto trimmed = line.trimmed() ;

	return trimmed.startsWith( QLatin1String( "[download] Destination:" ) ) ||
	       trimmed.startsWith( QLatin1String( "Destination:" ) ) ||
	       trimmed.startsWith( QLatin1String( "[Merger]" ) ) ||
	       trimmed.startsWith( QLatin1String( "[ExtractAudio]" ) ) ||
	       trimmed.contains( QLatin1String( "has already been downloaded" ) ) ;
}

double extractLineProgress( const QString& line )
{
	static const QRegularExpression percent( QStringLiteral( "(\\d{1,3}(?:\\.\\d+)?)\\s*%" ) ) ;

	if( isNonProgressLogLine( line ) ){

		return -1 ;
	}

	double m = -1 ;
	auto it = percent.globalMatch( line ) ;

	while( it.hasNext() ){

		m = qBound( 0.0,it.next().captured( 1 ).toDouble(),100.0 ) ;
	}

	return m ;
}

double parseProgressIn( const QString& text )
{
	const auto lines = text.split( QLatin1Char( '\n' ) ) ;
	const int start = lines.size() > 1 ? 1 : 0 ;

	double m = -1 ;

	for( int i = start ; i < lines.size() ; i++ ){

		const double pct = extractLineProgress( lines[ i ] ) ;

		if( pct >= 0 ){

			m = pct ;
		}
	}

	return m ;
}

ParsedLogStatus parseBasicLog( const QPlainTextEdit& log )
{
	ParsedLogStatus s ;

	// Recovered errors are followed by newer lines, so only the last report counts
	auto doc = log.document() ;

	if( !doc ){

		return s ;
	}

	auto block = doc->lastBlock() ;

	for( int i = 0 ; i < 40 && block.isValid() ; i++,block = block.previous() ){

		auto line = block.text().trimmed() ;

		if( line.startsWith( QLatin1String( "[media-downloader]" ) ) ){

			line = line.mid( 18 ).trimmed() ;
		}

		if( line.isEmpty() ||
		    line.startsWith( QLatin1String( "cmd:" ) ) ||
		    line.startsWith( QLatin1String( "***" ) ) ||
		    line.startsWith( QLatin1String( "---" ) ) ){

			continue ;
		}

		if( s.text.isEmpty() ){

			s.text = line ;

			const auto trFailed = QObject::tr( "Download Failed" ) ;
			const auto trFailedCore = QCoreApplication::translate( "QObject","Download Failed" ) ;
			const auto trCancelled1 = QCoreApplication::translate( "QObject","Download Cancelled" ) ;
			const auto trCancelled2 = QCoreApplication::translate( "QObject","Download cancelled" ) ;

			s.failed = line.startsWith( QLatin1String( "ERROR" ) ) ||
				   line.startsWith( QLatin1String( "Download Failed" ) ) ||
				   ( !trFailed.isEmpty() && line.startsWith( trFailed ) ) ||
				   ( !trFailedCore.isEmpty() && line.startsWith( trFailedCore ) ) ;

			s.cancelled = line.startsWith( QLatin1String( "Download Cancelled" ) ) ||
				      line.startsWith( QLatin1String( "Download cancelled" ) ) ||
				      ( !trCancelled1.isEmpty() && line.startsWith( trCancelled1 ) ) ||
				      ( !trCancelled2.isEmpty() && line.startsWith( trCancelled2 ) ) ;

			const double pct = extractLineProgress( line ) ;

			if( pct >= 0 ){

				s.percent = pct ;
				s.metric = extractMetric( line,pct ) ;
			}
		}

		if( !s.failed ){

			break ;
		}

		// The reason is more useful than the error code
		if( line.startsWith( QLatin1String( "ERROR" ) ) ){

			s.text = line ;
			s.hint = errorHintFor( line ) ;
			break ;
		}

		if( s.hint.isEmpty() ){

			s.hint = errorHintFor( line ) ;
		}
	}

	if( s.failed && s.hint.isEmpty() ){

		s.hint = errorHintFor( s.text ) ;
	}

	return s ;
}

ParsedRowText parseRowText( const QString& text,const QString& title )
{
	ParsedRowText r ;

	r.title = title ;

	const auto lines = text.split( QLatin1Char( '\n' ) ) ;

	for( const auto& it : lines ){

		auto line = it.trimmed() ;

		if( line.isEmpty() || line == title ){

			continue ;
		}

		const double pct = extractLineProgress( line ) ;

		if( pct >= 0 ){

			r.percent = pct ;
			r.metric = extractMetric( line,pct ) ;
		}

		r.details.append( line ) ;
	}

	if( r.title.isEmpty() && !r.details.isEmpty() ){

		r.title = r.details.takeLast() ;
	}

	return r ;
}

QString parseWebLink( const QString& text )
{
	static const QRegularExpression whitespace( QStringLiteral( "\\s" ) ) ;

	auto m = text.trimmed() ;

	auto matchedPair = []( QChar a,QChar b ){

		return ( a == QLatin1Char( '<' ) && b == QLatin1Char( '>' ) ) ||
		       ( a == QLatin1Char( '"' ) && b == QLatin1Char( '"' ) ) ||
		       ( a == QLatin1Char( '\'' ) && b == QLatin1Char( '\'' ) ) ||
		       ( a == QLatin1Char( '(' ) && b == QLatin1Char( ')' ) ) ||
		       ( a == QLatin1Char( '[' ) && b == QLatin1Char( ']' ) ) ;
	} ;

	// Links copied from chats and documents often come wrapped in matched delimiters
	while( m.size() > 1 && matchedPair( m.at( 0 ),m.at( m.size() - 1 ) ) ){

		m = m.mid( 1,m.size() - 2 ).trimmed() ;
	}

	if( m.isEmpty() || m.contains( whitespace ) ){

		return {} ;
	}

	auto valid = []( const QString& candidate ){

		QUrl url( candidate,QUrl::StrictMode ) ;

		const auto scheme = url.scheme().toLower() ;
		const auto web = scheme == QLatin1String( "http" ) || scheme == QLatin1String( "https" ) ;

		return web && url.isValid() && !url.host().isEmpty() ;
	} ;

	if( valid( m ) ){

		return m ;
	}

	// Trailing sentence punctuation like comma or semicolon from pasted text
	while( m.size() > 1 && QStringLiteral( ",;." ).contains( m.at( m.size() - 1 ) ) ){

		m.chop( 1 ) ;

		if( valid( m ) ){

			return m ;
		}
	}

	return {} ;
}

QStringList parseWebLinks( const QString& text )
{
	static const QRegularExpression splitter( QStringLiteral( "\\s+" ) ) ;

	QStringList out ;
	QSet< QString > seen ;

#if QT_VERSION >= QT_VERSION_CHECK( 5,14,0 )
	const auto tokens = text.split( splitter,Qt::SkipEmptyParts ) ;
#else
	const auto tokens = text.split( splitter,QString::SkipEmptyParts ) ;
#endif

	for( const auto& tok : tokens ){

		auto link = parseWebLink( tok ) ;

		if( !link.isEmpty() && !seen.contains( link ) ){

			seen.insert( link ) ;
			out.append( link ) ;
		}
	}

	return out ;
}

bool parseIsPlaylistLink( const QString& text )
{
	const auto link = parseWebLink( text ) ;

	if( link.isEmpty() ){

		return false ;
	}

	const QUrl u( link ) ;
	const auto host = u.host().toLower() ;
	const auto path = u.path().toLower() ;
	const QUrlQuery query( u ) ;

	const auto isYouTube = host == QLatin1String( "youtube.com" ) ||
			       host.endsWith( QLatin1String( ".youtube.com" ) ) ||
			       host == QLatin1String( "youtu.be" ) ;

	if( isYouTube ){

		if( path == QLatin1String( "/playlist" ) || path.startsWith( QLatin1String( "/playlist/" ) ) ){

			return true ;
		}

		if( path.startsWith( QLatin1String( "/@" ) ) ||
		    path.startsWith( QLatin1String( "/channel/" ) ) ||
		    path.startsWith( QLatin1String( "/c/" ) ) ||
		    path.startsWith( QLatin1String( "/user/" ) ) ){

			return true ;
		}

		if( query.hasQueryItem( QStringLiteral( "list" ) ) &&
		    !query.queryItemValue( QStringLiteral( "list" ) ).isEmpty() ){

			return true ;
		}

		return false ;
	}

	if( host == QLatin1String( "soundcloud.com" ) || host.endsWith( QLatin1String( ".soundcloud.com" ) ) ){

		return path.contains( QLatin1String( "/sets/" ) ) ;
	}

	if( host == QLatin1String( "vimeo.com" ) || host.endsWith( QLatin1String( ".vimeo.com" ) ) ){

		return path.contains( QLatin1String( "/album/" ) ) ||
		       path.contains( QLatin1String( "/showcase/" ) ) ;
	}

	if( host == QLatin1String( "bandcamp.com" ) || host.endsWith( QLatin1String( ".bandcamp.com" ) ) ){

		return path.contains( QLatin1String( "/album/" ) ) ;
	}

	if( host == QLatin1String( "twitch.tv" ) || host.endsWith( QLatin1String( ".twitch.tv" ) ) ){

		return path.contains( QLatin1String( "/collections/" ) ) ;
	}

	return false ;
}

QString formatShortUrl( const QString& link )
{
	const QUrl u( link ) ;

	if( !u.isValid() || u.host().isEmpty() ){

		return link.trimmed() ;
	}

	auto host = u.host() ;

	if( host.startsWith( QLatin1String( "www." ),Qt::CaseInsensitive ) ){

		host.remove( 0,4 ) ;
	}

	auto shortLink = host + u.path() ;

	if( u.hasQuery() ){

		shortLink += QLatin1Char( '?' ) + u.query() ;
	}

	if( shortLink.endsWith( QLatin1Char( '/' ) ) && shortLink.size() > host.size() ){

		shortLink.chop( 1 ) ;
	}

	return shortLink ;
}

QString normalizeTimeStamp( const QString& raw,bool * ok )
{
	auto setOk = [ ok ]( bool value ){

		if( ok ){

			*ok = value ;
		}
	} ;

	const auto trimmed = raw.trimmed() ;

	if( trimmed.isEmpty() ){

		setOk( true ) ;
		return {} ;
	}

	const auto parts = trimmed.split( QLatin1Char( ':' ) ) ;

	if( parts.isEmpty() || parts.size() > 3 ){

		setOk( false ) ;
		return {} ;
	}

	qint64 vals[ 3 ] = { 0,0,0 } ;

	for( int i = 0 ; i < parts.size() ; i++ ){

		const auto& part = parts[ i ] ;

		if( part.isEmpty() || part.size() > 6 ){

			setOk( false ) ;
			return {} ;
		}

		for( int j = 0 ; j < part.size() ; j++ ){

			if( !part.at( j ).isDigit() ){

				setOk( false ) ;
				return {} ;
			}
		}

		bool parsed = false ;
		vals[ i ] = part.toLongLong( &parsed ) ;

		if( !parsed || vals[ i ] < 0 ){

			setOk( false ) ;
			return {} ;
		}
	}

	qint64 totalSeconds = 0 ;

	if( parts.size() == 1 ){

		totalSeconds = vals[ 0 ] ;

	}else if( parts.size() == 2 ){

		if( vals[ 1 ] >= 60 ){

			setOk( false ) ;
			return {} ;
		}

		totalSeconds = vals[ 0 ] * 60 + vals[ 1 ] ;

	}else{
		if( vals[ 1 ] >= 60 || vals[ 2 ] >= 60 ){

			setOk( false ) ;
			return {} ;
		}

		totalSeconds = vals[ 0 ] * 3600 + vals[ 1 ] * 60 + vals[ 2 ] ;
	}

	const qint64 hours = totalSeconds / 3600 ;
	const qint64 mins  = ( totalSeconds % 3600 ) / 60 ;
	const qint64 secs  = totalSeconds % 60 ;

	if( hours > 999 ){

		setOk( false ) ;
		return {} ;
	}

	setOk( true ) ;

	return QStringLiteral( "%1:%2:%3" )
		.arg( hours,2,10,QLatin1Char( '0' ) )
		.arg( mins,2,10,QLatin1Char( '0' ) )
		.arg( secs,2,10,QLatin1Char( '0' ) ) ;
}

int parseTimeStampSeconds( const QString& normalized )
{
	bool ok = false ;
	const auto norm = normalizeTimeStamp( normalized,&ok ) ;

	if( !ok || norm.isEmpty() ){

		return -1 ;
	}

	const auto parts = norm.split( QLatin1Char( ':' ) ) ;

	if( parts.size() != 3 ){

		return -1 ;
	}

	return parts[ 0 ].toInt() * 3600 + parts[ 1 ].toInt() * 60 + parts[ 2 ].toInt() ;
}

QString formatByteSize( qint64 bytes )
{
	if( bytes <= 0 ){

		return QStringLiteral( "0 B" ) ;
	}

	if( bytes < 1024 ){

		return QString::number( bytes ) + QStringLiteral( " B" ) ;
	}

	static const char * const units[] = { "KB","MB","GB","TB" } ;

	double value = static_cast< double >( bytes ) / 1024.0 ;
	int unit = 0 ;

	while( value >= 1024.0 && unit < 3 ){

		value /= 1024.0 ;
		unit++ ;
	}

	const int decimals = value < 10.0 ? 2 : 1 ;

	return QString::number( value,'f',decimals ) + QLatin1Char( ' ' ) + QLatin1String( units[ unit ] ) ;
}

QString formatShortDate( qint64 epochSecs )
{
	if( epochSecs <= 0 ){

		return {} ;
	}

	const auto dt = QDateTime::fromSecsSinceEpoch( epochSecs ) ;

	if( !dt.isValid() ){

		return {} ;
	}

	const auto date = dt.date() ;
	const auto today = QDate::currentDate() ;

	if( date == today ){

		return QObject::tr( "Today" ) ;
	}

	if( date == today.addDays( -1 ) ){

		return QObject::tr( "Yesterday" ) ;
	}

	if( date.year() == today.year() ){

		return QLocale().toString( date,QStringLiteral( "MMM d" ) ) ;
	}

	return date.toString( QStringLiteral( "yyyy-MM-dd" ) ) ;
}

QString detectSiteName( const QString& link )
{
	const QUrl u = QUrl::fromUserInput( link.trimmed() ) ;

	if( !u.isValid() ){

		return {} ;
	}

	QString host = u.host().toLower() ;

	if( host.isEmpty() ){

		return {} ;
	}

	if( host.startsWith( QLatin1String( "www." ) ) ){

		host.remove( 0,4 ) ;
	}else if( host.startsWith( QLatin1String( "m." ) ) ){

		host.remove( 0,2 ) ;
	}else if( host.startsWith( QLatin1String( "music." ) ) ){

		host.remove( 0,6 ) ;
	}

	auto matches = [ &host ]( const char * domain ){

		const QLatin1String d( domain ) ;
		return host == d || host.endsWith( QLatin1Char( '.' ) + QString( d ) ) ;
	} ;

	if( matches( "youtube.com" ) || matches( "youtu.be" ) || matches( "youtube-nocookie.com" ) ){

		return QStringLiteral( "YouTube" ) ;
	}
	if( matches( "tiktok.com" ) || matches( "vm.tiktok.com" ) ){

		return QStringLiteral( "TikTok" ) ;
	}
	if( matches( "twitch.tv" ) ){

		return QStringLiteral( "Twitch" ) ;
	}
	if( matches( "instagram.com" ) || matches( "instagr.am" ) ){

		return QStringLiteral( "Instagram" ) ;
	}
	if( matches( "x.com" ) || matches( "twitter.com" ) || matches( "fxtwitter.com" ) || matches( "vxtwitter.com" ) ){

		return QStringLiteral( "X" ) ;
	}
	if( matches( "soundcloud.com" ) || matches( "snd.sc" ) ){

		return QStringLiteral( "SoundCloud" ) ;
	}
	if( matches( "vimeo.com" ) ){

		return QStringLiteral( "Vimeo" ) ;
	}
	if( matches( "reddit.com" ) || matches( "redd.it" ) ){

		return QStringLiteral( "Reddit" ) ;
	}
	if( matches( "bilibili.com" ) || matches( "b23.tv" ) ){

		return QStringLiteral( "Bilibili" ) ;
	}
	if( matches( "facebook.com" ) || matches( "fb.watch" ) ){

		return QStringLiteral( "Facebook" ) ;
	}
	if( matches( "dailymotion.com" ) || matches( "dai.ly" ) ){

		return QStringLiteral( "Dailymotion" ) ;
	}
	if( matches( "bandcamp.com" ) ){

		return QStringLiteral( "Bandcamp" ) ;
	}
	if( matches( "spotify.com" ) ){

		return QStringLiteral( "Spotify" ) ;
	}
	if( matches( "rumble.com" ) ){

		return QStringLiteral( "Rumble" ) ;
	}
	if( matches( "kick.com" ) ){

		return QStringLiteral( "Kick" ) ;
	}
	if( matches( "pinterest.com" ) || matches( "pin.it" ) ){

		return QStringLiteral( "Pinterest" ) ;
	}
	if( matches( "nicovideo.jp" ) || matches( "nico.ms" ) ){

		return QStringLiteral( "Niconico" ) ;
	}
	if( matches( "odysee.com" ) ){

		return QStringLiteral( "Odysee" ) ;
	}
	if( matches( "loom.com" ) ){

		return QStringLiteral( "Loom" ) ;
	}
	if( matches( "streamable.com" ) ){

		return QStringLiteral( "Streamable" ) ;
	}
	if( matches( "mixcloud.com" ) ){

		return QStringLiteral( "Mixcloud" ) ;
	}
	if( matches( "patreon.com" ) ){

		return QStringLiteral( "Patreon" ) ;
	}
	if( matches( "nebula.tv" ) ){

		return QStringLiteral( "Nebula" ) ;
	}
	if( matches( "ted.com" ) ){

		return QStringLiteral( "TED" ) ;
	}

	return {} ;
}
}
