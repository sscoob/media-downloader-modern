/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#ifndef MODERN_CONSTANTS_H
#define MODERN_CONSTANTS_H

#include <QAbstractButton>
#include <QString>
#include <QVariant>
#include <Qt>

namespace modern
{
	enum class PageIndex : int
	{
		Download = 0,
		Batch = 1,
		Playlist = 2,
		Library = 3,
		Settings = 4,
		About = 5,
		Count = 6
	} ;

	constexpr int pageIndex( PageIndex p )
	{
		return static_cast< int >( p ) ;
	}

	// Model data roles shared by tables, delegates and controllers.
	// MediaKindRole values: 0 = other, 1 = video, 2 = audio, 3 = folder.
	enum
	{
		StateRole = Qt::UserRole + 101,
		TitleRole = Qt::UserRole + 102,
		FilterHiddenRole = Qt::UserRole + 103,
		UrlRole = Qt::UserRole + 104,
		FilePathRole = Qt::UserRole + 105,
		LogIdRole = Qt::UserRole + 106,
		SizeRole = Qt::UserRole + 107,
		DateRole = Qt::UserRole + 108,
		IsFolderRole = Qt::UserRole + 109,
		MediaKindRole = Qt::UserRole + 110
	} ;

	enum class RowState
	{
		None,
		NotStarted,
		Running,
		Succeeded,
		Failed,
		Cancelled
	} ;

	inline RowState rowStateFromString( const QString& s )
	{
		if( s == QLatin1String( "Not Started" ) ){

			return RowState::NotStarted ;
		}

		if( s == QLatin1String( "Running" ) ){

			return RowState::Running ;
		}

		if( s == QLatin1String( "FinishedWithSuccess" ) ){

			return RowState::Succeeded ;
		}

		if( s == QLatin1String( "FinishedWithError" ) ){

			return RowState::Failed ;
		}

		if( s == QLatin1String( "FinishedCancelled" ) ){

			return RowState::Cancelled ;
		}

		return RowState::None ;
	}

	namespace prop
	{
		constexpr const char * const modern        = "modern" ;
		constexpr const char * const iconName      = "iconName" ;
		constexpr const char * const hasMenu       = "hasMenu" ;
		constexpr const char * const badge         = "badge" ;
		constexpr const char * const badgeCount    = "badgeCount" ;
		constexpr const char * const link          = "link" ;
		constexpr const char * const inlineControl = "modernInline" ;
		constexpr const char * const listOnly      = "modernListOnly" ;
		constexpr const char * const sourceKey     = "modernSourceKey" ;
		constexpr const char * const rtl           = "rtl" ;
	}

	inline bool isBasicDownloadRunning( const QAbstractButton * cancel )
	{
		return cancel && cancel->isEnabled() && !cancel->property( prop::listOnly ).toBool() ;
	}

	inline void setBasicListOnly( QAbstractButton * cancel,bool listOnly )
	{
		if( cancel ){

			cancel->setProperty( prop::listOnly,listOnly ) ;
		}
	}

	// Shared layout metrics (in logical pixels)
	constexpr int pageMarginH       = 32 ;
	constexpr int pageMarginTop     = 28 ;
	constexpr int pageMarginBottom  = 24 ;
	constexpr int dialogMarginH     = 24 ;
	constexpr int dialogMarginV     = 22 ;
	constexpr int cardMarginH       = 18 ;
	constexpr int cardMarginV       = 14 ;
	constexpr int compactBreakpoint = 900 ;
	constexpr int sidebarExpanded   = 224 ;
	constexpr int sidebarCompact    = 64 ;
}

#endif
